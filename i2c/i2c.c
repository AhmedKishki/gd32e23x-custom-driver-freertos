#include <stdbool.h>
#include <string.h>

#include "i2c.h"
#include "rc.h"
#include "gpio.h"

#include "FreeRTOS.h"
#include "gd32e23x_dma.h"
#include "gd32e23x_i2c.h"
#include "gd32e23x_rcu.h"
#include "task.h"
#include "semphr.h"

#if !defined(I2C_GPIO_PORT) || !defined(I2C_SCL_PIN) || !defined(I2C_SDA_PIN) \
    || !defined(I2C_SCL_AF) || !defined(I2C_SDA_AF)
#error "i2c requires I2C_GPIO_PORT, I2C_SCL_PIN, I2C_SDA_PIN, I2C_SCL_AF and I2C_SDA_AF in product.h"
#endif

_Static_assert(I2C_SCL_PIN != I2C_SDA_PIN,
               "I2C_SCL_PIN and I2C_SDA_PIN must be different pins");

/* This target has one fixed I2C controller. product.h supplies the bus
 * pins and their AF, and may set I2C_SPEED_HZ to the rate every device on its
 * bus accepts, up to fast mode. Without it the bus runs at standard-mode
 * 100 kHz; in particular, the BQ4050 only accepts 400 kHz after its optional
 * high-speed mode has been enabled separately. */
#define I2C_DEVICE                      I2C0
#define I2C_CLOCK                       RCU_I2C0
#if !defined(I2C_SPEED_HZ)
#define I2C_SPEED_HZ                    100000U
#endif

_Static_assert(I2C_SPEED_HZ >= 10000U && I2C_SPEED_HZ <= 400000U,
               "I2C_SPEED_HZ must be between 10 kHz and 400 kHz");

/* SCL/SDA run open-drain with a pull-up in alternate-function mode; the
 * recovery sequence drives the same pins open-drain as plain outputs. */
#define I2C_GPIO_MODE                   GPIO_MODE_AF
#define I2C_GPIO_PUPD                   GPIO_PUPD_PULLUP
#define I2C_GPIO_OTYPE                  GPIO_OTYPE_OD
#define I2C_GPIO_SPEED                  GPIO_OSPEED_50MHZ
#define I2C_RECOVERY_GPIO_MODE          GPIO_MODE_OUTPUT
#define I2C_RECOVERY_GPIO_PUPD          GPIO_PUPD_PULLUP
#define I2C_RECOVERY_GPIO_OTYPE         GPIO_OTYPE_OD
#define I2C_RECOVERY_GPIO_SPEED         GPIO_OSPEED_50MHZ

/* I2C RX has one fixed DMA assignment on this driver target. */
#undef I2C_RX_DMA_CLOCK
#undef I2C_RX_DMA_CHANNEL
#define I2C_RX_DMA_CLOCK                RCU_DMA
#define I2C_RX_DMA_CHANNEL              DMA_CH2

/* The controller always runs as a 7-bit master with ACK enabled on the
 * current byte; it is never addressed as a slave, so its own address is 0. */
#define I2C_DUTY_CYCLE                  I2C_DTCY_2
#define I2C_DRIVER_MODE                 I2C_I2CMODE_ENABLE
#define I2C_ADDRESS_FORMAT              I2C_ADDFORMAT_7BITS
#define I2C_OWN_ADDRESS                 0U
#define I2C_DRIVER_ACK_POSITION         I2C_ACKPOS_CURRENT
#define I2C_DRIVER_ACK_ENABLE           I2C_ACK_ENABLE


static const gpio_t pin_scl = {
    .port  = I2C_GPIO_PORT,
    .pin   = I2C_SCL_PIN,
    .mode  = I2C_GPIO_MODE,
    .pupd  = I2C_GPIO_PUPD,
    .otype = I2C_GPIO_OTYPE,
    .speed = I2C_GPIO_SPEED,
    .af    = I2C_SCL_AF,
};

static const gpio_t pin_sda = {
    .port  = I2C_GPIO_PORT,
    .pin   = I2C_SDA_PIN,
    .mode  = I2C_GPIO_MODE,
    .pupd  = I2C_GPIO_PUPD,
    .otype = I2C_GPIO_OTYPE,
    .speed = I2C_GPIO_SPEED,
    .af    = I2C_SDA_AF,
};

/* The recovery sequence changes both bus pins in one GPIO register write so
 * their open-drain latches remain synchronized. */
static const gpio_t recovery_pins = {
    .port  = I2C_GPIO_PORT,
    .pin   = I2C_SCL_PIN | I2C_SDA_PIN,
    .mode  = I2C_RECOVERY_GPIO_MODE,
    .pupd  = I2C_RECOVERY_GPIO_PUPD,
    .otype = I2C_RECOVERY_GPIO_OTYPE,
    .speed = I2C_RECOVERY_GPIO_SPEED,
    .af    = -1,
};

#if (configSUPPORT_STATIC_ALLOCATION == 1)
static StaticSemaphore_t i2c_mutex_buf;
#endif

/* Legacy externally-visible mutex handle (kept for backward compatibility);
 * all normal ownership goes through the transaction-level API below. */
SemaphoreHandle_t i2c_mutex = NULL;

/* One count byte plus the largest uint8_t-sized payload. The transaction
 * mutex makes this staging buffer single-owner. */
static uint8_t i2c_rx_buffer[256U];

static bool i2c_recovery_attempted;
static int i2c_recovery_result;

static void i2c_rx_dma_stop(void);


static bool i2c_address_valid(uint32_t address)
{
    return (address <= 0xFEU) && ((address & 0x01U) == 0U);
}

static void i2c_gpio_init(void)
{
    (void)gpio_config(&pin_scl);
    (void)gpio_config(&pin_sda);
}

static void i2c_restore_ack_state(void)
{
    i2c_ackpos_config(I2C_DEVICE, I2C_DRIVER_ACK_POSITION);
    i2c_ack_config(I2C_DEVICE, I2C_DRIVER_ACK_ENABLE);
}

static void i2c_periph_init(void)
{
    (void)gpio_enable_clock(&pin_scl);
    rcu_periph_clock_enable(I2C_CLOCK);
    rcu_periph_clock_enable(I2C_RX_DMA_CLOCK);

    dma_channel_disable(I2C_RX_DMA_CHANNEL);
    dma_deinit(I2C_RX_DMA_CHANNEL);
    i2c_deinit(I2C_DEVICE);
    i2c_gpio_init();
    i2c_clock_config(I2C_DEVICE, I2C_SPEED_HZ, I2C_DUTY_CYCLE);
    i2c_mode_addr_config(I2C_DEVICE, I2C_DRIVER_MODE,
                         I2C_ADDRESS_FORMAT, I2C_OWN_ADDRESS);
    i2c_enable(I2C_DEVICE);
    i2c_restore_ack_state();
}

static int i2c_lock(void)
{
    if (i2c_mutex == NULL) {
        return NOTREADY;
    }

    if (xSemaphoreTake(i2c_mutex, portMAX_DELAY) != pdTRUE) {
        return I2C_ERR_MUTEX;
    }

    i2c_recovery_attempted = false;
    i2c_recovery_result = OK;
    return OK;
}

static void i2c_unlock(void)
{
    (void)xSemaphoreGive(i2c_mutex);
}

static bool i2c_timed_out(TickType_t start, uint32_t *spins)
{
    const TickType_t timeout = pdMS_TO_TICKS(I2C_TIMEOUT_MS);

    if (*spins == 0U) {
        return true;
    }
    (*spins)--;

    return (timeout > 0U) &&
           ((TickType_t)(xTaskGetTickCount() - start) >= timeout);
}

static int i2c_check_errors(void)
{
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_BERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_BERR);
        return I2C_ERR_BUS;
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_LOSTARB) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_LOSTARB);
        return I2C_ERR_ARBLOST;
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_OUERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_OUERR);
        return I2C_ERR_OVERRUN;
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_PECERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_PECERR);
        return I2C_ERR_PEC;
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_SMBTO) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_SMBTO);
        return TIMEOUT;
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_AERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_AERR);
        return I2C_ERR_ACK;
    }

    return OK;
}

static void i2c_clear_errors(void)
{
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_BERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_BERR);
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_LOSTARB) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_LOSTARB);
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_OUERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_OUERR);
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_PECERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_PECERR);
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_SMBTO) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_SMBTO);
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_SMBALT) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_SMBALT);
    }
    if (i2c_flag_get(I2C_DEVICE, I2C_FLAG_AERR) != RESET) {
        i2c_flag_clear(I2C_DEVICE, I2C_FLAG_AERR);
    }
}

static int i2c_wait_flag(i2c_flag_enum flag, bool want_set)
{
    const TickType_t start = xTaskGetTickCount();
    uint32_t spins = I2C_TIMEOUT_SPINS;

    for (;;) {
        const int error = i2c_check_errors();
        if (error != OK) {
            return error;
        }

        const bool is_set =
            (i2c_flag_get(I2C_DEVICE, flag) != RESET);
        if (is_set == want_set) {
            return OK;
        }

        if (i2c_timed_out(start, &spins)) {
            return TIMEOUT;
        }
    }
}

/* Used while completing or aborting STOP. Existing error flags must not stop
 * the driver from observing that the physical bus has become idle. */
static int i2c_wait_idle_raw(void)
{
    const TickType_t start = xTaskGetTickCount();
    uint32_t spins = I2C_TIMEOUT_SPINS;

    while (i2c_flag_get(I2C_DEVICE, I2C_FLAG_I2CBSY) != RESET) {
        if (i2c_timed_out(start, &spins)) {
            return TIMEOUT;
        }
    }

    return OK;
}

static bool i2c_needs_recovery(int rc)
{
    return (rc == TIMEOUT) ||
           (rc == I2C_ERR_BUS) ||
           (rc == I2C_ERR_ARBLOST) ||
           (rc == I2C_ERR_OVERRUN) ||
           (rc == I2C_ERR_GENERIC);
}

static void i2c_recovery_delay(void)
{
    for (volatile uint32_t i = 0U;
         i < I2C_RECOVERY_DELAY_ITER; i++) {
        __NOP();
    }
}

static bool i2c_wait_line_high(const gpio_t *pin)
{
    for (uint32_t i = 0U; i < I2C_RECOVERY_STRETCH_ITER; i++) {
        if (gpio_read(pin)) {
            return true;
        }
        __NOP();
    }

    return false;
}

/* Caller already owns i2c_mutex. */
static int i2c_recover_bus_nolock(void)
{
    int rc = OK;

    i2c_rx_dma_stop();
    i2c_disable(I2C_DEVICE);
    i2c_deinit(I2C_DEVICE);

    /* Preload the open-drain latches high before changing from AF to GPIO.
     * This avoids briefly pulling either bus line low during the mode switch. */
    gpio_set(&recovery_pins);
    gpio_configure_mode(&recovery_pins);
    gpio_configure_output(&recovery_pins);
    i2c_recovery_delay();

    if (!i2c_wait_line_high(&pin_scl)) {
        rc = I2C_ERR_RECOVERY;
    }

    for (uint8_t i = 0U;
         rc == OK && i < I2C_RECOVERY_CLOCKS; i++) {
        if (gpio_read(&pin_sda)) {
            break;
        }

        gpio_reset(&pin_scl);
        i2c_recovery_delay();
        gpio_set(&pin_scl);

        if (!i2c_wait_line_high(&pin_scl)) {
            rc = I2C_ERR_RECOVERY;
            break;
        }
        i2c_recovery_delay();
    }

    if (rc == OK) {
        /* Generate STOP: SDA low while SCL low, then release SCL and SDA. */
        gpio_reset(&pin_scl);
        i2c_recovery_delay();
        gpio_reset(&pin_sda);
        i2c_recovery_delay();
        gpio_set(&pin_scl);

        if (!i2c_wait_line_high(&pin_scl)) {
            rc = I2C_ERR_RECOVERY;
        } else {
            i2c_recovery_delay();
            gpio_set(&pin_sda);
            i2c_recovery_delay();
        }
    }

    if (!gpio_read(&pin_scl) || !gpio_read(&pin_sda)) {
        rc = I2C_ERR_RECOVERY;
    }

    i2c_periph_init();
    return rc;
}

static int i2c_try_recover_nolock(void)
{
    if (i2c_recovery_attempted) {
        return (i2c_recovery_result == OK) ? I2C_ERR_RECOVERY
                                           : i2c_recovery_result;
    }

    i2c_recovery_attempted = true;
    i2c_recovery_result = i2c_recover_bus_nolock();
    return i2c_recovery_result;
}

static int i2c_wait_bus_idle(void)
{
    int rc = i2c_wait_idle_raw();
    if (rc == OK) {
        return OK;
    }

    rc = i2c_try_recover_nolock();
    if (rc != OK) {
        return rc;
    }

    return i2c_wait_idle_raw();
}

static int i2c_complete_stop(void)
{
    int transaction_rc = i2c_check_errors();
    const int idle_rc = i2c_wait_idle_raw();

    if (transaction_rc == OK) {
        transaction_rc = i2c_check_errors();
    }
    i2c_clear_errors();

    if (transaction_rc == OK && idle_rc == OK) {
        return OK;
    }

    const int cause = (transaction_rc != OK) ? transaction_rc : idle_rc;

    if (i2c_needs_recovery(cause) || idle_rc != OK) {
        const int recovery = i2c_try_recover_nolock();
        if (recovery != OK) {
            return recovery;
        }
    }

    return cause;
}

static int i2c_abort_transaction(int transaction_rc)
{
    i2c_stop_on_bus(I2C_DEVICE);
    int cleanup_rc = i2c_check_errors();
    const int idle_rc = i2c_wait_idle_raw();

    if (cleanup_rc == OK) {
        cleanup_rc = i2c_check_errors();
    }
    i2c_clear_errors();

    if (i2c_needs_recovery(transaction_rc) ||
        i2c_needs_recovery(cleanup_rc) || idle_rc != OK) {
        const int recovery = i2c_try_recover_nolock();
        if (recovery != OK) {
            i2c_restore_ack_state();
            return recovery;
        }
    }

    i2c_restore_ack_state();
    return transaction_rc;
}

static int i2c_start_common(uint32_t slave_address, uint32_t direction)
{
    i2c_start_on_bus(I2C_DEVICE);

    int rc = i2c_wait_flag(I2C_FLAG_SBSEND, true);
    if (rc != OK) {
        return rc;
    }

    i2c_master_addressing(I2C_DEVICE, slave_address, direction);

    rc = i2c_wait_flag(I2C_FLAG_ADDSEND, true);
    if (rc != OK) {
        return rc;
    }

    i2c_flag_clear(I2C_DEVICE, I2C_FLAG_ADDSEND);
    return OK;
}

static int i2c_start_first(uint32_t slave_address, uint32_t direction)
{
    i2c_clear_errors();
    i2c_restore_ack_state();

    int rc = i2c_wait_bus_idle();
    if (rc != OK) {
        return rc;
    }

    return i2c_start_common(slave_address, direction);
}

static void i2c_rx_dma_request_config(bool enabled)
{
    if (enabled) {
        I2C_CTL1(I2C_DEVICE) |= I2C_CTL1_DMAON;
    } else {
        I2C_CTL1(I2C_DEVICE) &= ~I2C_CTL1_DMAON;
    }
}

static void i2c_rx_dma_stop(void)
{
    i2c_rx_dma_request_config(false);
    i2c_dma_last_transfer_config(I2C_DEVICE, I2C_DMALST_OFF);
    dma_channel_disable(I2C_RX_DMA_CHANNEL);
    dma_flag_clear(I2C_RX_DMA_CHANNEL, DMA_FLAG_G);
}

static void i2c_rx_dma_prepare(uint16_t nbytes)
{
    dma_parameter_struct dma_init_params;

    i2c_rx_dma_stop();
    dma_deinit(I2C_RX_DMA_CHANNEL);
    dma_struct_para_init(&dma_init_params);

    /* The I2C driver owns its fixed RX DMA request channel. */
    dma_init_params.periph_addr =
        (uint32_t)(uintptr_t)&I2C_DATA(I2C_DEVICE);
    dma_init_params.periph_width = DMA_PERIPHERAL_WIDTH_8BIT;
    dma_init_params.memory_addr = (uint32_t)(uintptr_t)i2c_rx_buffer;
    dma_init_params.memory_width = DMA_MEMORY_WIDTH_8BIT;
    dma_init_params.number = nbytes;
    dma_init_params.priority = DMA_PRIORITY_ULTRA_HIGH;
    dma_init_params.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init_params.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init_params.direction = DMA_PERIPHERAL_TO_MEMORY;

    dma_init(I2C_RX_DMA_CHANNEL, &dma_init_params);
    dma_flag_clear(I2C_RX_DMA_CHANNEL, DMA_FLAG_G);
    dma_channel_enable(I2C_RX_DMA_CHANNEL);
}

static int i2c_wait_rx_dma(void)
{
    const TickType_t start = xTaskGetTickCount();
    uint32_t spins = I2C_TIMEOUT_SPINS;

    for (;;) {
        const int error = i2c_check_errors();
        if (error != OK) {
            return error;
        }

        if (dma_flag_get(I2C_RX_DMA_CHANNEL, DMA_FLAG_ERR) != RESET) {
            return I2C_ERR_GENERIC;
        }
        if (dma_flag_get(I2C_RX_DMA_CHANNEL, DMA_FLAG_FTF) != RESET) {
            return OK;
        }

        if (i2c_timed_out(start, &spins)) {
            return TIMEOUT;
        }
    }
}

static int i2c_restart_rx(uint32_t slave_address, uint16_t nbytes)
{
    i2c_ackpos_config(I2C_DEVICE, I2C_DRIVER_ACK_POSITION);
    i2c_ack_config(I2C_DEVICE, I2C_DRIVER_ACK_ENABLE);
    i2c_dma_last_transfer_config(I2C_DEVICE,
                                 (nbytes > 1U) ? I2C_DMALST_ON
                                               : I2C_DMALST_OFF);

    i2c_start_on_bus(I2C_DEVICE);

    int rc = i2c_wait_flag(I2C_FLAG_SBSEND, true);
    if (rc != OK) {
        return rc;
    }

    i2c_master_addressing(I2C_DEVICE, slave_address, I2C_RECEIVER);

    rc = i2c_wait_flag(I2C_FLAG_ADDSEND, true);
    if (rc != OK) {
        return rc;
    }

    if (nbytes == 1U) {
        i2c_ack_config(I2C_DEVICE, I2C_ACK_DISABLE);
    }

    i2c_flag_clear(I2C_DEVICE, I2C_FLAG_ADDSEND);
    i2c_rx_dma_request_config(true);

    if (nbytes == 1U) {
        i2c_stop_on_bus(I2C_DEVICE);
    }

    return OK;
}

static int i2c_data_tx(uint8_t data)
{
    int rc = i2c_wait_flag(I2C_FLAG_TBE, true);
    if (rc == OK) {
        i2c_data_transmit(I2C_DEVICE, data);
    }
    return rc;
}

static int i2c_data_tx_last(uint8_t data)
{
    int rc = i2c_data_tx(data);
    if (rc == OK) {
        rc = i2c_wait_flag(I2C_FLAG_BTC, true);
    }
    return rc;
}

static int i2c_receive_dma(uint16_t total, uint8_t *lead, uint8_t *data,
                           uint16_t data_length)
{
    int rc = i2c_wait_rx_dma();

    if (rc == OK && total > 1U) {
        i2c_stop_on_bus(I2C_DEVICE);
    }

    i2c_rx_dma_stop();

    if (rc == OK) {
        if (lead != NULL) {
            *lead = i2c_rx_buffer[0];
            memcpy(data, &i2c_rx_buffer[1], data_length);
        } else {
            memcpy(data, i2c_rx_buffer, data_length);
        }
    }

    return rc;
}

/* Register write, completed register byte, repeated START, register read. */
static int i2c_read_transaction(uint32_t slave_address,
                                uint8_t reg_address,
                                uint8_t *lead,
                                uint8_t *data,
                                uint16_t data_length)
{
    const uint16_t total =
        (uint16_t)(data_length + ((lead != NULL) ? 1U : 0U));

    int rc = i2c_start_first(slave_address, I2C_TRANSMITTER);

    /* BTC is required here. A repeated START must not race the register byte. */
    if (rc == OK) {
        rc = i2c_data_tx_last(reg_address);
    }
    if (rc == OK) {
        i2c_rx_dma_prepare(total);
    }
    if (rc == OK) {
        rc = i2c_restart_rx(slave_address, total);
    }
    if (rc == OK) {
        rc = i2c_receive_dma(total, lead, data, data_length);
    } else {
        i2c_rx_dma_stop();
    }

    if (rc == OK) {
        rc = i2c_complete_stop();
    } else {
        rc = i2c_abort_transaction(rc);
    }

    i2c_restore_ack_state();
    return rc;
}

static int i2c_probe_address(uint8_t address)
{
    int rc = i2c_start_first(address, I2C_TRANSMITTER);

    if (rc == OK) {
        i2c_stop_on_bus(I2C_DEVICE);
        rc = i2c_complete_stop();
    } else {
        rc = i2c_abort_transaction(rc);
    }

    return rc;
}


int i2c_init(void)
{
    if (i2c_mutex == NULL) {
#if (configSUPPORT_STATIC_ALLOCATION == 1)
        i2c_mutex = xSemaphoreCreateMutexStatic(&i2c_mutex_buf);
#elif (configSUPPORT_DYNAMIC_ALLOCATION == 1)
        i2c_mutex = xSemaphoreCreateMutex();
#else
#error "I2C requires FreeRTOS static or dynamic allocation support"
#endif
        if (i2c_mutex == NULL) {
            return FAULT;
        }
    }

    /* A zero-time take is valid before the scheduler starts and also prevents
     * a late reinitialization from trampling an active transaction. */
    if (xSemaphoreTake(i2c_mutex, 0U) != pdTRUE) {
        return BUSY;
    }

    i2c_recovery_attempted = false;
    i2c_recovery_result = OK;
    i2c_periph_init();
    const int rc = i2c_wait_bus_idle();

    i2c_unlock();
    return rc;
}

int i2c_recover_bus(void)
{
    int rc = i2c_lock();
    if (rc != OK) {
        return rc;
    }

    rc = i2c_recover_bus_nolock();

    i2c_unlock();
    return rc;
}

int i2c_write_contiguous(uint32_t slave_address, uint8_t reg_address,
                         const uint8_t *data, uint8_t length)
{
    if (!i2c_address_valid(slave_address) || data == NULL || length == 0U) {
        return BADPARAM;
    }

    int rc = i2c_lock();
    if (rc != OK) {
        return rc;
    }

    rc = i2c_start_first(slave_address, I2C_TRANSMITTER);
    if (rc == OK) {
        rc = i2c_data_tx(reg_address);
    }

    for (uint8_t i = 0U; rc == OK && i < length; i++) {
        if (i == (uint8_t)(length - 1U)) {
            rc = i2c_data_tx_last(data[i]);
        } else {
            rc = i2c_data_tx(data[i]);
        }
    }

    if (rc == OK) {
        i2c_stop_on_bus(I2C_DEVICE);
        rc = i2c_complete_stop();
    } else {
        rc = i2c_abort_transaction(rc);
    }

    i2c_unlock();
    return rc;
}

int i2c_read_contiguous(uint32_t slave_address, uint8_t reg_address,
                        uint8_t *out, uint8_t length)
{
    if (!i2c_address_valid(slave_address) || out == NULL || length == 0U) {
        return BADPARAM;
    }

    int rc = i2c_lock();
    if (rc != OK) {
        return rc;
    }

    rc = i2c_read_transaction(slave_address, reg_address, NULL, out, length);

    i2c_unlock();
    return rc;
}

int i2c_write_burst(uint32_t target_address, const uint8_t *data,
                    size_t total_size)
{
    if (!i2c_address_valid(target_address) ||
        data == NULL || total_size == 0U) {
        return BADPARAM;
    }

    int rc = i2c_lock();
    if (rc != OK) {
        return rc;
    }

    size_t offset = 0U;

    while (rc == OK && offset < total_size) {
        size_t chunk_size = total_size - offset;
        if (chunk_size > I2C_BURST_CHUNK_MAX) {
            chunk_size = I2C_BURST_CHUNK_MAX;
        }

        rc = i2c_start_first(target_address, I2C_TRANSMITTER);

        for (size_t i = 0U; rc == OK && i < chunk_size; i++) {
            if (i == (chunk_size - 1U)) {
                rc = i2c_data_tx_last(data[offset + i]);
            } else {
                rc = i2c_data_tx(data[offset + i]);
            }
        }

        if (rc == OK) {
            i2c_stop_on_bus(I2C_DEVICE);
            rc = i2c_complete_stop();
        } else {
            rc = i2c_abort_transaction(rc);
        }

        if (rc != OK) {
            break;
        }

        offset += chunk_size;
        if (offset < total_size) {
            vTaskDelay(pdMS_TO_TICKS(I2C_BURST_DELAY_MS));
        }
    }

    i2c_unlock();
    return rc;
}

int i2c_smbus_write_byte(uint32_t slave_address, uint8_t reg_address,
                         const uint8_t *data)
{
    return i2c_write_contiguous(slave_address, reg_address, data, 1U);
}

int i2c_smbus_read_byte(uint32_t slave_address, uint8_t reg_address,
                        uint8_t *out)
{
    return i2c_read_contiguous(slave_address, reg_address, out, 1U);
}

int i2c_smbus_write_word(uint32_t slave_address, uint8_t reg_address,
                         const uint8_t *data)
{
    return i2c_write_contiguous(slave_address, reg_address, data, 2U);
}

int i2c_smbus_read_word(uint32_t slave_address, uint8_t reg_address,
                        uint8_t *out)
{
    return i2c_read_contiguous(slave_address, reg_address, out, 2U);
}

int i2c_smbus_write_block(uint32_t slave_address, uint8_t reg_address,
                          const uint8_t *block, uint8_t write_size)
{
    if (!i2c_address_valid(slave_address) ||
        block == NULL || write_size == 0U) {
        return BADPARAM;
    }

    int rc = i2c_lock();
    if (rc != OK) {
        return rc;
    }

    rc = i2c_start_first(slave_address, I2C_TRANSMITTER);
    if (rc == OK) {
        rc = i2c_data_tx(reg_address);
    }
    if (rc == OK) {
        rc = i2c_data_tx(write_size);
    }

    for (uint8_t i = 0U; rc == OK && i < write_size; i++) {
        if (i == (uint8_t)(write_size - 1U)) {
            rc = i2c_data_tx_last(block[i]);
        } else {
            rc = i2c_data_tx(block[i]);
        }
    }

    if (rc == OK) {
        i2c_stop_on_bus(I2C_DEVICE);
        rc = i2c_complete_stop();
    } else {
        rc = i2c_abort_transaction(rc);
    }

    i2c_unlock();
    return rc;
}

int i2c_smbus_read_block(uint32_t slave_address, uint8_t reg_address,
                         uint8_t *block, uint8_t read_size)
{
    if (!i2c_address_valid(slave_address) ||
        block == NULL || read_size == 0U) {
        return BADPARAM;
    }

    int rc = i2c_lock();
    if (rc != OK) {
        return rc;
    }

    uint8_t byte_count = 0U;
    rc = i2c_read_transaction(slave_address, reg_address,
                              &byte_count, block, read_size);

    /* Some devices advertise the full register size while callers
     * intentionally read only a prefix. Reject only a short reply. */
    if (rc == OK && byte_count < read_size) {
        rc = I2C_ERR_PROTOCOL;
    }

    i2c_unlock();
    return rc;
}

size_t i2c_scan(uint8_t *out_addrs, size_t num_addrs)
{
    if (out_addrs == NULL || num_addrs == 0U) {
        return 0U;
    }

    memset(out_addrs, 0xFF, num_addrs);

    size_t found = 0U;

    /* 8-bit write forms of the standard 7-bit range 0x08 through 0x77. */
    for (uint16_t address = 0x10U;
         address <= 0xEEU && found < num_addrs; address += 2U) {
        if (i2c_lock() != OK) {
            break;
        }

        const int rc = i2c_probe_address((uint8_t)address);
        i2c_unlock();

        if (rc == OK) {
            out_addrs[found++] = (uint8_t)address;
        } else if (rc != I2C_ERR_ACK && rc != I2C_ERR_NACK) {
            break;
        }
    }

    return found;
}
