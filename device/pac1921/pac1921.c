
#include <stddef.h>
#include <stdint.h>

#include "pac1921.h"
#include "rc.h"
#include "gpio.h"
#include "i2c.h"

#include "FreeRTOS.h"
#include "task.h"

#if !defined(PAC1921_I2C_ADDRESS) || !defined(PAC1921_READ_INT_GPIO_PORT) \
    || !defined(PAC1921_READ_INT_GPIO_PIN)
#error "pac1921 requires PAC1921_I2C_ADDRESS, PAC1921_READ_INT_GPIO_PORT and PAC1921_READ_INT_GPIO_PIN in product.h"
#endif

_Static_assert((PAC1921_I2C_ADDRESS & 1U) == 0U && PAC1921_I2C_ADDRESS <= 0xFEU,
               "PAC1921_I2C_ADDRESS must be an 8-bit I2C write address");

typedef struct {
    uint16_t voltage;
    uint16_t current;
    uint16_t power;
    uint16_t samples;
    uint8_t overflow;
} pac_raw_measurements_t;

typedef enum {
    PAC_RESULT_VOLTAGE_MV = 0,
    PAC_RESULT_CURRENT_MA,
    PAC_RESULT_POWER_MW,
    PAC_RESULT_POWER_UW
} pac_result_selection_t;

/* Internal request bit selecting the legacy full-block snapshot. It is outside
 * the published mask, so no caller can ask for it. */
#define PAC1921_REQUEST_SAMPLES                   (1U << 7)

/* The quantities a legacy snapshot carries. */
#define PAC1921_LEGACY_REQUEST                    \
    (PAC1921_REQUEST_ALL | PAC1921_REQUEST_SAMPLES)

/* How long a completed measurement stays valid before the driver re-reads the
 * device. Driver behaviour, not a board fact. */
#define PAC1921_CACHE_VALID_US                   50000U

static const gpio_t read_int = {
    .port  = PAC1921_READ_INT_GPIO_PORT,
    .pin   = PAC1921_READ_INT_GPIO_PIN,
    .mode  = GPIO_MODE_OUTPUT,
    .pupd  = GPIO_PUPD_NONE,
    .otype = GPIO_OTYPE_PP,
    .speed = GPIO_OSPEED_50MHZ,
    .af    = -1,
};

static bool ready = false;
static bool measurement_active = false;
static TickType_t measurement_start_tick = 0;
static TickType_t measurement_required_ticks = 0;
static bool cache_valid = false;
static TickType_t cache_tick = 0;
static pac_measurements_t cached_measurements;

static volatile uint8_t last_overflow = 0U;
static volatile uint8_t last_gain = 0U;
static volatile uint8_t last_integration = 0U;
static volatile uint8_t last_control = 0U;
static volatile uint8_t last_revision = 0U;


/*
 * vTaskDelay() can wake almost one tick before its nominal wall-clock delay.
 * Round upward and add one tick so the requested minimum has elapsed.
 */
_Static_assert((1000000UL % configTICK_RATE_HZ) == 0UL,
               "pac1921 requires configTICK_RATE_HZ to divide 1000000, so a tick is a whole number of microseconds");

static TickType_t pac_minimum_delay_ticks(uint32_t minimum_us)
{
    const uint32_t us_per_tick = 1000000UL / configTICK_RATE_HZ;
    const uint32_t rounded_up_ticks =
        (minimum_us + (us_per_tick - 1UL)) / us_per_tick;

    return (TickType_t)(rounded_up_ticks + 1UL);
}

static int pac_write_register(uint8_t reg, uint8_t value)
{
    return i2c_write_contiguous(PAC1921_I2C_ADDRESS, reg, &value, 1U);
}

static int pac_read_configuration(uint8_t registers[3])
{
    int rc;

    if (registers == NULL) {
        return BADPARAM;
    }

    rc = i2c_read_contiguous(PAC1921_I2C_ADDRESS,
                             PAC1921_REG_GAIN,
                             registers,
                             3U);
    if (rc != OK) {
        return rc;
    }

    last_gain = registers[0];
    last_integration = registers[1];
    last_control = registers[2];

    return OK;
}

static int pac_verify_configuration(void)
{
    uint8_t registers[3];
    int rc = pac_read_configuration(registers);

    if (rc != OK) {
        return rc;
    }

    if ((registers[0] != PAC1921_GAIN_CONFIG) ||
        (registers[1] != PAC1921_INTEGRATION_PIN_CONFIG) ||
        (registers[2] != PAC1921_DEFAULT_CONTROL)) {
        return NOTREADY;
    }

    return OK;
}

static int pac_configure(void)
{
    int rc;

    /* READ/INT is low, so the device remains in Read while settings change. */
    rc = pac_write_register(PAC1921_REG_INTEGRATION,
                            PAC1921_INTEGRATION_PIN_CONFIG);
    if (rc != OK) {
        return rc;
    }

    rc = pac_write_register(PAC1921_REG_GAIN, PAC1921_GAIN_CONFIG);
    if (rc != OK) {
        return rc;
    }

    /* MXSL = 11 selects VPOWER free-run. It is never changed at runtime. */
    rc = pac_write_register(PAC1921_REG_CONTROL,
                            PAC1921_DEFAULT_CONTROL);
    if (rc != OK) {
        return rc;
    }

    return pac_verify_configuration();
}

static uint16_t pac_decode_result(const uint8_t data[2])
{
    const uint16_t register_value =
        ((uint16_t)data[0] << 8) | (uint16_t)data[1];

    return (register_value >> 6) & 0x03FFU;
}

static uint16_t pac_decode_samples(const uint8_t data[2])
{
    const uint16_t register_value =
        ((uint16_t)data[0] << 8) | (uint16_t)data[1];

    return (register_value >> 4) & 0x0FFFU;
}

/*
 * Scale a 10-bit result to its full scale, rounded to the nearest unit. The
 * full scale is split into whole 1023ths and a remainder, so no product leaves
 * 32 bits; pac1921.h keeps every full scale whole, which makes this equal to
 * the datasheet equation rounded to nearest.
 */
static uint32_t pac_scale_result(uint16_t raw, uint32_t full_scale)
{
    const uint32_t divisor = (uint32_t)PAC1921_RESULT_DIVISOR;
    const uint32_t whole = full_scale / divisor;
    const uint32_t remainder = full_scale % divisor;

    return ((uint32_t)raw * whole) +
           ((((uint32_t)raw * remainder) + (divisor / 2U)) / divisor);
}

static uint32_t pac_voltage_mV_from_raw(uint16_t raw)
{
    return pac_scale_result(raw, (uint32_t)PAC1921_VOLTAGE_FULL_SCALE_MV);
}

static uint32_t pac_current_mA_from_raw(uint16_t raw)
{
    return pac_scale_result(raw, (uint32_t)PAC1921_CURRENT_FULL_SCALE_MA);
}

static uint32_t pac_power_mW_from_raw(uint16_t raw)
{
    return pac_scale_result(raw, (uint32_t)PAC1921_POWER_FULL_SCALE_MW);
}

static uint32_t pac_power_uW_from_raw(uint16_t raw)
{
    return pac_scale_result(raw, (uint32_t)PAC1921_POWER_FULL_SCALE_UW);
}

static int pac_read_raw_snapshot(pac_raw_measurements_t *raw)
{
    uint8_t registers[PAC1921_MEASUREMENT_BLOCK_LENGTH];
    int rc;

    if (raw == NULL) {
        return BADPARAM;
    }

    rc = i2c_read_contiguous(PAC1921_I2C_ADDRESS,
                             PAC1921_REG_VBUS_RESULT,
                             registers,
                             sizeof(registers));
    if (rc != OK) {
        ready = false;
        return rc;
    }

    raw->voltage = pac_decode_result(
        &registers[PAC1921_VBUS_BLOCK_OFFSET]);
    raw->current = pac_decode_result(
        &registers[PAC1921_VSENSE_BLOCK_OFFSET]);
    raw->power = pac_decode_result(
        &registers[PAC1921_VPOWER_BLOCK_OFFSET]);
    raw->samples = pac_decode_samples(
        &registers[PAC1921_SAMPLES_BLOCK_OFFSET]);
    raw->overflow =
        registers[PAC1921_OVERFLOW_BLOCK_OFFSET] & PAC1921_OVERFLOW_MASK;

    last_overflow = raw->overflow;
    return OK;
}

/*
 * Transfer only the result registers the request mask names. Overflow is
 * adjacent to VPOWER, so a power read brings both in one transaction; a read
 * that does not want power takes the overflow byte alone. VBUS and VSENSE are
 * adjacent, so asking for both costs one transaction instead of two.
 */
static int pac_read_raw_requested(uint8_t request_mask,
                                  pac_raw_measurements_t *raw)
{
    const bool read_power = ((request_mask & PAC1921_REQUEST_POWER) != 0U);
    const bool read_voltage =
        ((request_mask & PAC1921_REQUEST_VOLTAGE) != 0U);
    const bool read_current =
        ((request_mask & PAC1921_REQUEST_CURRENT) != 0U);
    uint8_t registers[4];
    int rc;

    rc = i2c_read_contiguous(PAC1921_I2C_ADDRESS,
                             PAC1921_REG_OVERFLOW,
                             registers,
                             read_power ? 3U : 1U);
    if (rc != OK) {
        ready = false;
        return rc;
    }

    raw->overflow = registers[0] & PAC1921_OVERFLOW_MASK;
    last_overflow = raw->overflow;

    if (read_power) {
        raw->power = pac_decode_result(&registers[1]);
    }

    if (read_voltage) {
        rc = i2c_read_contiguous(PAC1921_I2C_ADDRESS,
                                 PAC1921_REG_VBUS_RESULT,
                                 registers,
                                 read_current ? 4U : 2U);
        if (rc != OK) {
            ready = false;
            return rc;
        }

        raw->voltage = pac_decode_result(&registers[0]);

        if (read_current) {
            raw->current = pac_decode_result(&registers[2]);
        }
    } else if (read_current) {
        rc = i2c_read_contiguous(PAC1921_I2C_ADDRESS,
                                 PAC1921_REG_VSENSE_RESULT,
                                 registers,
                                 2U);
        if (rc != OK) {
            ready = false;
            return rc;
        }

        raw->current = pac_decode_result(&registers[0]);
    }

    return OK;
}

static bool pac_request_is_valid(uint8_t request_mask, uint8_t allowed)
{
    return (request_mask != 0U) &&
           ((request_mask & (uint8_t)(~allowed)) == 0U);
}

static void pac_convert_snapshot(const pac_raw_measurements_t *raw,
                                 pac_measurements_t *measurements)
{
    measurements->voltage_raw = raw->voltage;
    measurements->current_raw = raw->current;
    measurements->power_raw = raw->power;
    measurements->samples = raw->samples;
    measurements->voltage_mV =
        (int32_t)pac_voltage_mV_from_raw(raw->voltage);
    measurements->current_mA =
        (int32_t)pac_current_mA_from_raw(raw->current);
    measurements->power_mW =
        (int32_t)pac_power_mW_from_raw(raw->power);
    measurements->power_uW =
        (int32_t)pac_power_uW_from_raw(raw->power);
    measurements->overflow = raw->overflow;
}

static void pac_begin_integration(bool clear_overflow)
{
    measurement_required_ticks =
        pac_minimum_delay_ticks(PAC1921_MEASUREMENT_MINIMUM_US);

    if (clear_overflow) {
        last_overflow = 0U;
    }

    /* High permits continuous free-run integration. */
    gpio_set(&read_int);
    measurement_start_tick = xTaskGetTickCount();
    measurement_active = true;
}

/*
 * The one acquisition sequence, shared by the legacy and the selective readers:
 * freeze the snapshot, honour the electrical latch-settle requirement, run the
 * block read the request needs, then begin the next integration period before
 * the caller converts anything. A transfer failure invalidates the driver, so
 * the caller re-initialises rather than reading a stale period.
 */
static int pac_consume(uint8_t request_mask, pac_raw_measurements_t *raw)
{
    int rc;

    if (raw == NULL) {
        return BADPARAM;
    }

    if (!pac_request_is_valid(request_mask, PAC1921_LEGACY_REQUEST)) {
        return BADPARAM;
    }

    if (!pac_measurement_ready()) {
        return NOTREADY;
    }

    /* Low freezes the latest completed VPOWER, VBUS and VSENSE period. */
    gpio_reset(&read_int);
    measurement_active = false;

    /*
     * No microsecond delay facility exists in this library: FreeRTOS owns
     * SysTick, and the vendor peripheral tree offers no cycle-accurate wait that
     * would not change a hardware resource contract. At 1 kHz this rounds the
     * 42 us latch-settle maximum up to two ticks, and the conservative tick
     * rounding is retained rather than replaced with an unverified wait.
     */
    vTaskDelay(pac_minimum_delay_ticks(PAC1921_RESULT_SETTLE_MAX_US));

    if ((request_mask & PAC1921_REQUEST_SAMPLES) != 0U) {
        rc = pac_read_raw_snapshot(raw);
    } else {
        /* A selective read carries neither samples nor micro-watts, so it never
         * produces the complete snapshot the sequential pac_read_avg_*() calls
         * share and must not leave a stale cache entry behind. */
        cache_valid = false;
        rc = pac_read_raw_requested(request_mask, raw);
    }

    if (rc != OK) {
        cache_valid = false;
        return rc;
    }

    /* Begin the next internally timed free-run period immediately. */
    pac_begin_integration(false);

    return OK;
}

static bool pac_cached_snapshot_is_valid(void)
{
    const TickType_t cache_valid_ticks =
        pac_minimum_delay_ticks(PAC1921_CACHE_VALID_US);
    TickType_t elapsed;

    if (!cache_valid) {
        return false;
    }

    elapsed = xTaskGetTickCount() - cache_tick;
    return elapsed <= cache_valid_ticks;
}

static int pac_init_if_needed(void)
{
    uint8_t id[3];
    int rc;

    if (ready) {
        return OK;
    }

    measurement_active = false;
    cache_valid = false;
    last_overflow = 0U;

    rc = gpio_config(&read_int);
    if (rc != OK) {
        return rc;
    }

    /* Low selects Read state while the PAC1921 is identified and configured. */
    gpio_reset(&read_int);

    rc = i2c_read_contiguous(PAC1921_I2C_ADDRESS,
                             PAC1921_REG_PRODUCT_ID,
                             id,
                             sizeof(id));
    if (rc == OK) {
        last_revision = id[2];
        if ((id[0] != PAC1921_PRODUCT_ID) ||
            (id[1] != PAC1921_MANUFACTURER_ID)) {
            rc = NOTREADY;
        }
    }

    if (rc == OK) {
        rc = pac_configure();
    }

    ready = (rc == OK);
    return rc;
}

int pac_init(void)
{
    return pac_init_if_needed();
}

int pac_measurement_start(void)
{
    int rc = pac_init_if_needed();

    if (rc != OK) {
        return rc;
    }

    if (measurement_active) {
        return NOTREADY;
    }

    pac_begin_integration(true);

    return OK;
}

bool pac_measurement_ready(void)
{
    TickType_t elapsed;

    if (!ready || !measurement_active) {
        return false;
    }

    elapsed = xTaskGetTickCount() - measurement_start_tick;
    return elapsed >= measurement_required_ticks;
}

int pac_measurement_read(pac_measurements_t *measurements)
{
    pac_raw_measurements_t raw;
    int rc;

    if (measurements == NULL) {
        return BADPARAM;
    }

    rc = pac_consume(PAC1921_LEGACY_REQUEST, &raw);
    if (rc != OK) {
        return rc;
    }

    pac_convert_snapshot(&raw, measurements);
    cached_measurements = *measurements;
    cache_tick = xTaskGetTickCount();
    cache_valid = true;

    if (raw.overflow != 0U) {
        return FAULT;
    }

    return OK;
}

static void pac_convert_requested(uint8_t request_mask,
                                  const pac_raw_measurements_t *raw,
                                  pac_selected_measurements_t *measurements)
{
    measurements->overflow = raw->overflow;
    measurements->request_mask = request_mask;

    if ((request_mask & PAC1921_REQUEST_VOLTAGE) != 0U) {
        measurements->voltage_mV =
            (int32_t)pac_voltage_mV_from_raw(raw->voltage);
    }

    if ((request_mask & PAC1921_REQUEST_CURRENT) != 0U) {
        measurements->current_mA =
            (int32_t)pac_current_mA_from_raw(raw->current);
    }

    if ((request_mask & PAC1921_REQUEST_POWER) != 0U) {
        measurements->power_mW =
            (int32_t)pac_power_mW_from_raw(raw->power);
    }
}

int pac_measurement_read_selected(uint8_t request_mask,
                                  pac_selected_measurements_t *measurements)
{
    pac_raw_measurements_t raw = {0};
    int rc;

    if (measurements == NULL) {
        return BADPARAM;
    }

    if (!pac_request_is_valid(request_mask, PAC1921_REQUEST_ALL)) {
        return BADPARAM;
    }

    rc = pac_consume(request_mask, &raw);
    if (rc != OK) {
        return rc;
    }

    pac_convert_requested(request_mask, &raw, measurements);

    return OK;
}

int pac_measurement_cancel(void)
{
    if (!ready) {
        return NOTREADY;
    }

    gpio_reset(&read_int);
    measurement_active = false;
    cache_valid = false;
    last_overflow = 0U;

    return OK;
}

int pac_read_avg_all(pac_measurements_t *measurements)
{
    TickType_t elapsed;
    int rc;

    if (measurements == NULL) {
        return BADPARAM;
    }

    if (!measurement_active) {
        rc = pac_measurement_start();
        if (rc != OK) {
            return rc;
        }
    }

    elapsed = xTaskGetTickCount() - measurement_start_tick;
    if (elapsed < measurement_required_ticks) {
        vTaskDelay(measurement_required_ticks - elapsed);
    }

    return pac_measurement_read(measurements);
}

int pac_read_avg_selected(uint8_t request_mask,
                          pac_selected_measurements_t *measurements)
{
    TickType_t elapsed;
    int rc;

    if (measurements == NULL) {
        return BADPARAM;
    }

    if (!pac_request_is_valid(request_mask, PAC1921_REQUEST_ALL)) {
        return BADPARAM;
    }

    if (!measurement_active) {
        rc = pac_measurement_start();
        if (rc != OK) {
            return rc;
        }
    }

    elapsed = xTaskGetTickCount() - measurement_start_tick;
    if (elapsed < measurement_required_ticks) {
        vTaskDelay(measurement_required_ticks - elapsed);
    }

    return pac_measurement_read_selected(request_mask, measurements);
}

static int pac_read_single(int32_t *result,
                           uint8_t overflow_mask,
                           pac_result_selection_t selection)
{
    pac_measurements_t measurements;
    int rc;

    if (result == NULL) {
        return BADPARAM;
    }

    if (pac_cached_snapshot_is_valid()) {
        measurements = cached_measurements;
        rc = (measurements.overflow != 0U) ? FAULT : OK;
    } else {
        rc = pac_read_avg_all(&measurements);
        if ((rc != OK) && (rc != FAULT)) {
            return rc;
        }
    }

    if ((measurements.overflow & overflow_mask) != 0U) {
        return FAULT;
    }

    switch (selection) {
    case PAC_RESULT_VOLTAGE_MV:
        *result = measurements.voltage_mV;
        break;
    case PAC_RESULT_CURRENT_MA:
        *result = measurements.current_mA;
        break;
    case PAC_RESULT_POWER_MW:
        *result = measurements.power_mW;
        break;
    case PAC_RESULT_POWER_UW:
        *result = measurements.power_uW;
        break;
    default:
        return BADPARAM;
    }

    return OK;
}

int pac_read_avg_voltage_mV(int32_t *voltage_mV)
{
    return pac_read_single(voltage_mV,
                           PAC1921_VBUS_OVERFLOW,
                           PAC_RESULT_VOLTAGE_MV);
}

int pac_read_avg_current_mA(int32_t *current_mA)
{
    return pac_read_single(current_mA,
                           PAC1921_VSENSE_OVERFLOW,
                           PAC_RESULT_CURRENT_MA);
}

int pac_read_avg_power_mW(int32_t *power_mW)
{
    return pac_read_single(power_mW,
                           PAC1921_OVERFLOW_MASK,
                           PAC_RESULT_POWER_MW);
}

int pac_read_avg_power_uW(int32_t *power_uW)
{
    return pac_read_single(power_uW,
                           PAC1921_OVERFLOW_MASK,
                           PAC_RESULT_POWER_UW);
}

uint8_t pac_last_overflow_get(void)
{
    return last_overflow;
}

uint8_t pac_last_gain_get(void)
{
    return last_gain;
}

uint8_t pac_last_integration_get(void)
{
    return last_integration;
}

uint8_t pac_last_control_get(void)
{
    return last_control;
}

uint8_t pac_last_revision_get(void)
{
    return last_revision;
}
