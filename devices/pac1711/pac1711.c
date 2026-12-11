#include <stdint.h>

#include "pac1711.h"
#include "i2c.h"
#include "rc.h"
#include "FreeRTOS.h"
#include "task.h"

/* Settings the driver needs from product.h. */
#ifndef PAC1711_I2C_ADDRESS
#error "pac1711 requires PAC1711_I2C_ADDRESS in product.h"
#endif
#ifndef PAC1711_SAMPLE_COUNT
#error "pac1711 requires PAC1711_SAMPLE_COUNT in product.h"
#endif
#ifndef PAC1711_RSHUNT_UOHM
#error "pac1711 requires PAC1711_RSHUNT_UOHM in product.h"
#endif

/* A0 and A1 select 1000 000b to 1001 111b (Table 5-1): 8-bit write addresses 0x80 to 0x9E. */
#if (PAC1711_I2C_ADDRESS < 0x80U) || (PAC1711_I2C_ADDRESS > 0x9EU) || ((PAC1711_I2C_ADDRESS & 0x01U) != 0U)
#error "PAC1711_I2C_ADDRESS in product.h must be an even address from 0x80 to 0x9E"
#endif

/* Registers and their sizes in bytes: DS20007058A, Table 6-1. */
#define PAC1711_REG_REFRESH             0x00U
#define PAC1711_REG_CONTROL             0x01U
#define PAC1711_REG_ACC_COUNT           0x02U
#define PAC1711_REG_VACC                0x03U

#define PAC1711_CONTROL_BYTES           2U
#define PAC1711_ACC_COUNT_BYTES         4U
#define PAC1711_VACC_BYTES              7U

/* CONTROL: Register 6-2. The driver sets SAMPLE_MODE and AVERAGE; every other
 * setting keeps its default value. */
#define PAC1711_SINGLE_SHOT_AWAKE_AVERAGE   0b1001U
#define PAC1711_SLEEP_STATE                 0b1110U

/* AVERAGE from the number of samples per measurement set in product.h. */
#if PAC1711_SAMPLE_COUNT == 4
#define PAC1711_AVERAGE                     0b000U
#elif PAC1711_SAMPLE_COUNT == 8
#define PAC1711_AVERAGE                     0b001U
#elif PAC1711_SAMPLE_COUNT == 16
#define PAC1711_AVERAGE                     0b010U
#elif PAC1711_SAMPLE_COUNT == 32
#define PAC1711_AVERAGE                     0b011U
#elif PAC1711_SAMPLE_COUNT == 64
#define PAC1711_AVERAGE                     0b101U
#elif PAC1711_SAMPLE_COUNT == 128
#define PAC1711_AVERAGE                     0b111U
#else
#error "PAC1711_SAMPLE_COUNT must be 4, 8, 16, 32, 64 or 128"
#endif

#define PAC1711_CONTROL_SAMPLE_MODE         (PAC1711_SINGLE_SHOT_AWAKE_AVERAGE << 12)
#define PAC1711_CONTROL_SAMPLE_MODE_SLEEP   (PAC1711_SLEEP_STATE << 12)
#define PAC1711_CONTROL_GPIO_ALERT1         (0b01U << 10)
#define PAC1711_CONTROL_SLOW_ALERT0         (0b01U << 8)
#define PAC1711_CONTROL_AVERAGE             (PAC1711_AVERAGE << 5)
#define PAC1711_CONTROL_AA                  (0b0U << 4)
#define PAC1711_CONTROL_ACC_CONFIG          (0b00U << 2)
#define PAC1711_CONTROL_AUTO_REFRESH        (0b00U << 0)

#define PAC1711_CONTROL (PAC1711_CONTROL_SAMPLE_MODE | \
                         PAC1711_CONTROL_GPIO_ALERT1 | \
                         PAC1711_CONTROL_SLOW_ALERT0 | \
                         PAC1711_CONTROL_AVERAGE | \
                         PAC1711_CONTROL_AA | \
                         PAC1711_CONTROL_ACC_CONFIG | \
                         PAC1711_CONTROL_AUTO_REFRESH)

/* Init enters the Sleep state before Single-shot Awake Average: §4.9.1, Note 1. */
#define PAC1711_CONTROL_SLEEP (PAC1711_CONTROL_SAMPLE_MODE_SLEEP | \
                               PAC1711_CONTROL_GPIO_ALERT1 | \
                               PAC1711_CONTROL_SLOW_ALERT0 | \
                               PAC1711_CONTROL_AVERAGE | \
                               PAC1711_CONTROL_AA | \
                               PAC1711_CONTROL_ACC_CONFIG | \
                               PAC1711_CONTROL_AUTO_REFRESH)

/* One measurement takes 1 ms per sample ("A conversion cycle lasts 1 ms by
 * default", §1.2) plus a 5 ms guard. */
#define PAC1711_CONVERSION_CYCLE_MS         1U
#define PAC1711_MEASUREMENT_GUARD_MS        5U
#define PAC1711_MEASUREMENT_WAIT_MS ((PAC1711_SAMPLE_COUNT * PAC1711_CONVERSION_CYCLE_MS) + PAC1711_MEASUREMENT_GUARD_MS)

/* Eq. 4-5, unipolar ranges: FSR_P = FSV_BUS x FSV_SENSE / RSHUNT, with FSV_BUS = 42 V and
 * FSV_SENSE = 100 mV. mV x uV / uOhm gives mW. */
#define PAC1711_FSV_BUS_MV                  42000U
#define PAC1711_FSV_SENSE_UV                100000U
#define PAC1711_FSR_P_MW ((uint64_t)PAC1711_FSV_BUS_MV * PAC1711_FSV_SENSE_UV / PAC1711_RSHUNT_UOHM)

/* Eq. 4-6: P = FSR_P x VPOWER / 2^24. */
#define PAC1711_VPOWER_DENOMINATOR          (1ULL << 24)

/* tINT_T: time to first communications after power-up, 20 ms maximum (§1.2). */
#define PAC1711_POWER_UP_WAIT_MS            20U

/* vTaskDelay can end up to one tick early (FreeRTOS tasks.c), so one tick is added. */
static void pac1711_wait_at_least_ms(uint32_t wait_ms)
{
    vTaskDelay(pdMS_TO_TICKS(wait_ms) + 1U);
}

/* REFRESH is a Send Byte: the command alone, without data (§5.6.5, Register 6-1). */
static int pac1711_refresh(void)
{
    const uint8_t command = PAC1711_REG_REFRESH;

    return i2c_write_burst(PAC1711_I2C_ADDRESS, &command, 1U);
}

/* "All SMBus DATA bytes are sent MSB first" (§5.1.5). */
static int pac1711_write_control(uint16_t control)
{
    const uint8_t data[PAC1711_CONTROL_BYTES] = {(uint8_t)(control >> 8), (uint8_t)control};

    return i2c_write_contiguous(PAC1711_I2C_ADDRESS, PAC1711_REG_CONTROL,
                                data, PAC1711_CONTROL_BYTES);
}

int pac1711_init(void)
{
    int rc;

    pac1711_wait_at_least_ms(PAC1711_POWER_UP_WAIT_MS);

    rc = pac1711_write_control(PAC1711_CONTROL_SLEEP);
    if (rc == OK) {
        rc = pac1711_refresh();
    }
    if (rc == OK) {
        /* A conversion in progress completes before the new mode applies (Register 6-2). */
        pac1711_wait_at_least_ms(PAC1711_MEASUREMENT_WAIT_MS);
        rc = pac1711_write_control(PAC1711_CONTROL);
    }
    if (rc == OK) {
        /* The first refresh after entering Single-shot mode must be Refresh (§4.9.1, Note 3). */
        rc = pac1711_refresh();
    }
    if (rc == OK) {
        /* The first conversion adds a wake-up delay (§4.9.1, Note 2) and triggers are
         * ignored until it completes (§4.9). */
        pac1711_wait_at_least_ms(PAC1711_MEASUREMENT_WAIT_MS);
    }
    return rc;
}

/* "All SMBus DATA bytes are sent MSB first" (§5.1.5). */
static uint64_t pac1711_from_msb_first(const uint8_t *bytes, uint8_t count)
{
    uint64_t value = 0U;

    for (uint8_t i = 0U; i < count; i++) {
        value = (value << 8) | bytes[i];
    }
    return value;
}

int pac1711_measure_power_mw(void)
{
    uint8_t data[PAC1711_ACC_COUNT_BYTES + PAC1711_VACC_BYTES];
    const uint8_t *acc_count_bytes = &data[0];
    const uint8_t *vacc_bytes = &data[PAC1711_ACC_COUNT_BYTES];
    int rc;

    rc = pac1711_refresh();
    if (rc == OK) {
        pac1711_wait_at_least_ms(PAC1711_MEASUREMENT_WAIT_MS);
        /* ACC_COUNT (02h) and VACC (03h) in one read: the read loop runs on (Figure 5-2). */
        rc = i2c_read_contiguous(PAC1711_I2C_ADDRESS, PAC1711_REG_ACC_COUNT, data, sizeof(data));
    }
    if (rc != OK) {
        return rc;
    }

    const uint64_t acc_count = pac1711_from_msb_first(acc_count_bytes, PAC1711_ACC_COUNT_BYTES);
    const uint64_t vacc = pac1711_from_msb_first(vacc_bytes, PAC1711_VACC_BYTES);

    if (acc_count == 0U) {
        return NOTREADY;
    }

    const uint64_t vpower_average = vacc / acc_count;

    return (int)(vpower_average * PAC1711_FSR_P_MW / PAC1711_VPOWER_DENOMINATOR);
}
