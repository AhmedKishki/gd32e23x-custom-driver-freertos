#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "product.h"

/* Product calibration and address settings are supplied by product.h.
 * The i2c driver takes the left-shifted address (default 7-bit 0x4C). */

/* Control registers. */
#define PAC1921_REG_GAIN                         0x00U
#define PAC1921_REG_INTEGRATION                  0x01U
#define PAC1921_REG_CONTROL                      0x02U

/* Measurement registers. */
#define PAC1921_REG_VBUS_RESULT                  0x10U
#define PAC1921_REG_VSENSE_RESULT                0x12U
#define PAC1921_REG_OVERFLOW                     0x1CU
#define PAC1921_REG_VPOWER_RESULT                0x1DU
#define PAC1921_REG_SAMPLES                      0x21U

/* Identification registers. */
#define PAC1921_REG_PRODUCT_ID                   0xFDU
#define PAC1921_REG_MANUFACTURER_ID              0xFEU
#define PAC1921_REG_REVISION_ID                  0xFFU
#define PAC1921_PRODUCT_ID                       0x5BU
#define PAC1921_MANUFACTURER_ID                  0x5DU

/* DI_GAIN and DV_GAIN codes are product calibration settings. */

#if !defined(PAC1921_DI_GAIN_CODE) || !defined(PAC1921_DV_GAIN_CODE) \
    || !defined(PAC1921_RSENSE_UOHM) \
    || !defined(PAC1921_DESIGN_MAX_CURRENT_MA) \
    || !defined(PAC1921_DESIGN_MAX_POWER_MW) \
    || !defined(PAC1921_SAMPLE_COUNT)
#error "pac1921 requires PAC1921_DI_GAIN_CODE, PAC1921_DV_GAIN_CODE, PAC1921_RSENSE_UOHM, PAC1921_DESIGN_MAX_CURRENT_MA, PAC1921_DESIGN_MAX_POWER_MW and PAC1921_SAMPLE_COUNT in product.h"
#endif

#if PAC1921_DI_GAIN_CODE > 7U
#error "PAC1921 DI gain code must be between 0 and 7"
#endif

#if PAC1921_DV_GAIN_CODE > 5U
#error "PAC1921 DV gain code must be between 0 and 5"
#endif

#if PAC1921_RSENSE_UOHM == 0ULL
#error "PAC1921 shunt resistance cannot be zero"
#endif

#define PAC1921_DI_GAIN                          (1ULL << PAC1921_DI_GAIN_CODE)
#define PAC1921_DV_GAIN                          (1ULL << PAC1921_DV_GAIN_CODE)

#define PAC1921_CURRENT_FULL_SCALE_MA            \
    (100000000ULL / (PAC1921_RSENSE_UOHM * PAC1921_DI_GAIN))

#define PAC1921_VOLTAGE_FULL_SCALE_MV            \
    (32000ULL / PAC1921_DV_GAIN)

#define PAC1921_POWER_FULL_SCALE_MW              \
    (3200000000ULL /                              \
     (PAC1921_RSENSE_UOHM * PAC1921_DI_GAIN * PAC1921_DV_GAIN))

#define PAC1921_POWER_FULL_SCALE_UW              \
    (3200000000000ULL /                           \
     (PAC1921_RSENSE_UOHM * PAC1921_DI_GAIN * PAC1921_DV_GAIN))

#if PAC1921_CURRENT_FULL_SCALE_MA < PAC1921_DESIGN_MAX_CURRENT_MA
#error "PAC1921 current full scale is below PAC1921_DESIGN_MAX_CURRENT_MA"
#endif

#if PAC1921_POWER_FULL_SCALE_MW < PAC1921_DESIGN_MAX_POWER_MW
#error "PAC1921 power full scale is below PAC1921_DESIGN_MAX_POWER_MW"
#endif

/* The conversions scale these full scales in 32-bit arithmetic. That equals
 * the datasheet equation only when each full scale is a whole number of its
 * unit, and the microwatt one must fit the int32_t the measurements carry. */
#if (32000ULL % PAC1921_DV_GAIN) != 0ULL
#error "PAC1921_DV_GAIN_CODE must give a whole-millivolt voltage full scale"
#endif

#if (100000000ULL % (PAC1921_RSENSE_UOHM * PAC1921_DI_GAIN)) != 0ULL
#error "PAC1921_RSENSE_UOHM and PAC1921_DI_GAIN_CODE must give a whole-milliamp current full scale"
#endif

#if (3200000000ULL % \
     (PAC1921_RSENSE_UOHM * PAC1921_DI_GAIN * PAC1921_DV_GAIN)) != 0ULL
#error "PAC1921_RSENSE_UOHM and the gain codes must give a whole-milliwatt power full scale"
#endif

#if PAC1921_POWER_FULL_SCALE_UW > 2147483647ULL
#error "PAC1921 power full scale must fit an int32_t in microwatts"
#endif

/* I_RES = V_RES = 1 selects the faster 11-bit ADC resolution. */
#define PAC1921_GAIN_CONFIG                      \
    ((1U << 7) |                                 \
     (1U << 6) |                                 \
     (PAC1921_DI_GAIN_CODE << 3) |               \
     PAC1921_DV_GAIN_CODE)

/*
 * MXSL = 11 selects VPOWER free-run integration. The analogue OUT pin is not
 * required; VBUS, VSENSE and VPOWER are read from their SMBus registers.
 */
#define PAC1921_CONTROL_VPOWER_FREERUN           (3U << 6)
#define PAC1921_CONTROL_MODE_MASK                (3U << 6)
#define PAC1921_DEFAULT_CONTROL                  PAC1921_CONTROL_VPOWER_FREERUN

/* The post-filter setting is driver behaviour, not a board fact. product.h
 * chooses the averaging window, PAC1921_SAMPLE_COUNT. */
#define PAC1921_POST_FILTERS_ENABLED             0U

/*
 * Supported free-run sample counts are powers of two from 1 through 2048.
 * SMPL selects the internally timed averaging period.
 */
/* Worst-case VPOWER periods from the PAC1921 timing table. */
#if PAC1921_SAMPLE_COUNT == 1U
#define PAC1921_SAMPLE_CODE                      0U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       930U
#define PAC1921_FILTERED_POWER_PERIOD_US         2720U
#elif PAC1921_SAMPLE_COUNT == 2U
#define PAC1921_SAMPLE_CODE                      1U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       1460U
#define PAC1921_FILTERED_POWER_PERIOD_US         4050U
#elif PAC1921_SAMPLE_COUNT == 4U
#define PAC1921_SAMPLE_CODE                      2U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       2410U
#define PAC1921_FILTERED_POWER_PERIOD_US         6790U
#elif PAC1921_SAMPLE_COUNT == 8U
#define PAC1921_SAMPLE_CODE                      3U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       4320U
#define PAC1921_FILTERED_POWER_PERIOD_US         12200U
#elif PAC1921_SAMPLE_COUNT == 16U
#define PAC1921_SAMPLE_CODE                      4U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       8050U
#define PAC1921_FILTERED_POWER_PERIOD_US         23000U
#elif PAC1921_SAMPLE_COUNT == 32U
#define PAC1921_SAMPLE_CODE                      5U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       16100U
#define PAC1921_FILTERED_POWER_PERIOD_US         46000U
#elif PAC1921_SAMPLE_COUNT == 64U
#define PAC1921_SAMPLE_CODE                      6U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       32100U
#define PAC1921_FILTERED_POWER_PERIOD_US         92000U
#elif PAC1921_SAMPLE_COUNT == 128U
#define PAC1921_SAMPLE_CODE                      7U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       64200U
#define PAC1921_FILTERED_POWER_PERIOD_US         184000U
#elif PAC1921_SAMPLE_COUNT == 256U
#define PAC1921_SAMPLE_CODE                      8U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       128300U
#define PAC1921_FILTERED_POWER_PERIOD_US         368000U
#elif PAC1921_SAMPLE_COUNT == 512U
#define PAC1921_SAMPLE_CODE                      9U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       257000U
#define PAC1921_FILTERED_POWER_PERIOD_US         736000U
#elif PAC1921_SAMPLE_COUNT == 1024U
#define PAC1921_SAMPLE_CODE                      10U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       513000U
#define PAC1921_FILTERED_POWER_PERIOD_US         1471000U
#elif PAC1921_SAMPLE_COUNT == 2048U
#define PAC1921_SAMPLE_CODE                      11U
#define PAC1921_UNFILTERED_POWER_PERIOD_US       1026000U
#define PAC1921_FILTERED_POWER_PERIOD_US         2941000U
#else
#error "PAC1921_SAMPLE_COUNT must be a power of two from 1 to 2048"
#endif

#if PAC1921_POST_FILTERS_ENABLED == 1U
#define PAC1921_FILTER_CONFIG                    ((1U << 3) | (1U << 2))
/* Conservative timing for both enabled post-filters. */
#define PAC1921_POWER_PERIOD_US                  PAC1921_FILTERED_POWER_PERIOD_US
#elif PAC1921_POST_FILTERS_ENABLED == 0U
#define PAC1921_FILTER_CONFIG                    0U
#define PAC1921_POWER_PERIOD_US                  PAC1921_UNFILTERED_POWER_PERIOD_US
#else
#error "PAC1921_POST_FILTERS_ENABLED must be zero or one"
#endif

#define PAC1921_SAMPLE_CONFIG                    (PAC1921_SAMPLE_CODE << 4)

/* READ/INT_OVR = 0: the external READ/INT pin controls the power state. */
#define PAC1921_INTEGRATION_PIN_CONFIG           \
    (PAC1921_SAMPLE_CONFIG | PAC1921_FILTER_CONFIG)

/* Datasheet worst-case state-transition timing. */
#define PAC1921_START_INTEGRATION_MAX_US         86U
#define PAC1921_RESULT_SETTLE_MAX_US             42U
#define PAC1921_MEASUREMENT_MINIMUM_US           \
    (PAC1921_POWER_PERIOD_US + PAC1921_START_INTEGRATION_MAX_US)

/* Legacy sequential single-channel calls reuse the same coherent snapshot;
 * the cache duration is driver-owned. Selective reads bypass this cache. */

/* Measurement block 10h through 25h, matching the Linux snapshot. */
#define PAC1921_MEASUREMENT_BLOCK_LENGTH         22U
#define PAC1921_VBUS_BLOCK_OFFSET                0U
#define PAC1921_VSENSE_BLOCK_OFFSET              2U
#define PAC1921_OVERFLOW_BLOCK_OFFSET            12U
#define PAC1921_VPOWER_BLOCK_OFFSET              13U
#define PAC1921_SAMPLES_BLOCK_OFFSET             17U

/* Overflow register bits. */
#define PAC1921_VPOWER_OVERFLOW                  (1U << 0)
#define PAC1921_VBUS_OVERFLOW                    (1U << 1)
#define PAC1921_VSENSE_OVERFLOW                  (1U << 2)
#define PAC1921_OVERFLOW_MASK                    0x07U

/* The PAC1921 datasheet conversion equations use 1023 as the divisor. */
#define PAC1921_RESULT_DIVISOR                   1023ULL

typedef struct {
    uint16_t voltage_raw;
    uint16_t current_raw;
    uint16_t power_raw;
    uint16_t samples;
    int32_t voltage_mV;
    int32_t current_mA;
    int32_t power_mW;
    int32_t power_uW;
    uint8_t overflow;
} pac_measurements_t;

/*
 * Selective acquisition request mask. A mask names the quantities one
 * measurement needs, so the driver transfers only their result registers.
 * Overflow is never part of the mask: every read fetches it, because it reports
 * a range fault for each channel the caller may then reject.
 */
#define PAC1921_REQUEST_VOLTAGE                   (1U << 0)
#define PAC1921_REQUEST_CURRENT                   (1U << 1)
#define PAC1921_REQUEST_POWER                     (1U << 2)
#define PAC1921_REQUEST_ALL                       \
    (PAC1921_REQUEST_VOLTAGE | PAC1921_REQUEST_CURRENT | PAC1921_REQUEST_POWER)

typedef struct {
    /* Overflow register bits, masked to the three channel faults. */
    uint8_t overflow;
    /* Quantities this snapshot carries; the others hold no result. */
    uint8_t request_mask;
    int32_t voltage_mV;
    int32_t current_mA;
    int32_t power_mW;
} pac_selected_measurements_t;

int pac_init(void);

/*
 * Non-blocking free-run acquisition with physical READ/INT snapshot control:
 *
 *   pac_measurement_start();
 *   ...perform other work...
 *   if (pac_measurement_ready()) {
 *       pac_measurement_read(&measurements);
 *   }
 *
 * READ/INT is a state-control input, not a conversion-complete interrupt.
 * High permits continuous free-run integration. Low freezes a coherent
 * snapshot. pac_measurement_read() reads that snapshot and automatically
 * returns READ/INT high to begin the next averaging period.
 */
int pac_measurement_start(void);
bool pac_measurement_ready(void);
int pac_measurement_read(pac_measurements_t *measurements);
int pac_measurement_cancel(void);

/*
 * Blocking compatibility API. pac_read_avg_all() waits only until the current
 * free-run period has produced a complete result, snapshots all channels, and
 * immediately starts the next period. It fills the structure even when it
 * returns FAULT because an overflow flag was present.
 */
int pac_read_avg_all(pac_measurements_t *measurements);

/*
 * Selective counterparts of pac_measurement_read() and pac_read_avg_all().
 * They share the existing start, readiness, cancellation, latch and restart
 * state, so there is one timing state machine and one acquisition sequence,
 * but they transfer only the registers the request mask names:
 *
 *   power            1Ch..1Eh   3 bytes in 1 transaction
 *   voltage          10h..11h   2 bytes in 1 transaction, plus 1Ch
 *   current          12h..13h   2 bytes in 1 transaction, plus 1Ch
 *   voltage+current  10h..13h   4 bytes in 1 transaction, plus 1Ch
 *   power+voltage                 1Ch..1Eh and 10h..11h
 *
 * The snapshot is frozen by READ/INT before any of these transactions, so a
 * requested combination always describes one integration period. A range fault
 * is reported in the overflow field rather than as a return code, leaving each
 * caller to reject the channel faults its own result depends on.
 *
 * These functions never reuse the legacy cache: each call consumes exactly one
 * hardware acquisition.
 */
int pac_measurement_read_selected(uint8_t request_mask,
                                  pac_selected_measurements_t *measurements);
int pac_read_avg_selected(uint8_t request_mask,
                          pac_selected_measurements_t *measurements);

int pac_read_avg_voltage_mV(int32_t *voltage_mV);
int pac_read_avg_current_mA(int32_t *current_mA);
int pac_read_avg_power_mW(int32_t *power_mW);
int pac_read_avg_power_uW(int32_t *power_uW);

/* Last hardware state, suitable for diagnostics or live watch. */
uint8_t pac_last_overflow_get(void);
uint8_t pac_last_gain_get(void);
uint8_t pac_last_integration_get(void);
uint8_t pac_last_control_get(void);
uint8_t pac_last_revision_get(void);
