#include "is31fl.h"

#include <string.h>

#include "product.h"
#include "gpio.h"
#include "i2c.h"
#include "rc.h"

#if !defined(IS31FL_I2C_ADDRESS) || !defined(IS31FL_EN_GPIO_PORT) \
    || !defined(IS31FL_EN_GPIO_PIN) || !defined(IS31FL_EN_ACTIVE_LEVEL)
#error "is31fl requires IS31FL_I2C_ADDRESS, IS31FL_EN_GPIO_PORT, IS31FL_EN_GPIO_PIN and IS31FL_EN_ACTIVE_LEVEL in product.h"
#endif

_Static_assert((IS31FL_I2C_ADDRESS & 1U) == 0U && IS31FL_I2C_ADDRESS <= 0xFEU,
               "IS31FL_I2C_ADDRESS must be an 8-bit I2C write address");
_Static_assert(IS31FL_EN_ACTIVE_LEVEL <= 1U,
               "IS31FL_EN_ACTIVE_LEVEL must be 0 or 1");

/* The external enable is always driven as a plain push-pull output. Its pin
 * and active polarity remain product properties. */
#define IS31FL_EN_GPIO_MODE          GPIO_MODE_OUTPUT
#define IS31FL_EN_GPIO_PUPD          GPIO_PUPD_NONE
#define IS31FL_EN_GPIO_OTYPE         GPIO_OTYPE_PP
#define IS31FL_EN_GPIO_SPEED         GPIO_OSPEED_50MHZ
#define IS31FL_EN_GPIO_AF            (-1)

#define IS31FL_PWM_REGISTER_COUNT    \
    (IS31FL_REG_PWM_END - IS31FL_REG_PWM_START + 1U)
#define IS31FL_PWM_BYTES_PER_OUTPUT     2U
#define IS31FL_SCALING_BYTES_PER_OUTPUT 1U

/* Unchanged outputs between two changed ones are rewritten when the gap is at
 * most this long: their few bytes cost less than the START, address, register
 * and STOP of a second transaction and its bus-lock round trip. */
#define IS31FL_FLUSH_MERGE_GAP       2U

_Static_assert(IS31FL_PWM_REGISTER_COUNT
                   == IS31FL_PWM_BYTES_PER_OUTPUT * IS31FL_OUTPUT_COUNT,
               "IS31FL PWM registers must be two bytes per output");
_Static_assert(IS31FL_REG_SCALING_END - IS31FL_REG_SCALING_START + 1U
                   == IS31FL_SCALING_BYTES_PER_OUTPUT * IS31FL_OUTPUT_COUNT,
               "IS31FL scaling registers must be one byte per output");


/* A register bank addressed per output: `staged` is the register image written
 * to the bus directly, and `device` mirrors what the device holds as long as
 * *device_known. Only the first byte of each output carries a value, so PWM
 * keeps PWM_H at zero in 8-bit mode and scaling has one byte per output. */
typedef struct {
    uint8_t first_register;
    uint8_t bytes_per_output;
    bool latches_with_update;   /* scaling applies on write, PWM needs 49h */
    uint8_t *staged;
    uint8_t *device;
    bool *device_known;
} register_bank_t;

static const gpio_t is31fl_enable = {
    .port  = IS31FL_EN_GPIO_PORT,
    .pin   = IS31FL_EN_GPIO_PIN,
    .mode  = IS31FL_EN_GPIO_MODE,
    .pupd  = IS31FL_EN_GPIO_PUPD,
    .otype = IS31FL_EN_GPIO_OTYPE,
    .speed = IS31FL_EN_GPIO_SPEED,
    .af    = IS31FL_EN_GPIO_AF,
};

/* Staged image of 01h~48h, indexed from 01h. */
static uint8_t staged_pwm[IS31FL_PWM_REGISTER_COUNT];
static uint8_t device_pwm[IS31FL_OUTPUT_COUNT];

/* Staged image of 4Ah~6Dh, indexed from 4Ah. */
static uint8_t staged_scaling[IS31FL_OUTPUT_COUNT];
static uint8_t device_scaling[IS31FL_OUTPUT_COUNT];

static struct {
    bool initialised;
    bool enabled;
    bool latch_pending;
    bool pwm_known;
    bool scaling_known;
    bool global_current_known;
    uint8_t global_current;
} device;

static const register_bank_t pwm_bank = {
    .first_register = IS31FL_REG_PWM_START,
    .bytes_per_output = IS31FL_PWM_BYTES_PER_OUTPUT,
    .latches_with_update = true,
    .staged = staged_pwm,
    .device = device_pwm,
    .device_known = &device.pwm_known,
};

static const register_bank_t scaling_bank = {
    .first_register = IS31FL_REG_SCALING_START,
    .bytes_per_output = IS31FL_SCALING_BYTES_PER_OUTPUT,
    .latches_with_update = false,
    .staged = staged_scaling,
    .device = device_scaling,
    .device_known = &device.scaling_known,
};


static int is31fl_write_byte(uint8_t reg, uint8_t value)
{
    return i2c_write_contiguous(
        IS31FL_I2C_ADDRESS, reg, &value, 1U);
}

static uint8_t staged_offset(const register_bank_t *bank, uint8_t index)
{
    return (uint8_t)(index * bank->bytes_per_output);
}

static void set_staged_value(const register_bank_t *bank, uint8_t index,
                             uint8_t value)
{
    bank->staged[staged_offset(bank, index)] = value;
}

static void stage_all_values(const register_bank_t *bank, uint8_t value)
{
    for (uint8_t index = 0U; index < IS31FL_OUTPUT_COUNT; index++) {
        set_staged_value(bank, index, value);
    }
}

static int stage_output_value(const register_bank_t *bank, uint8_t output,
                              uint8_t value)
{
    if (output == 0U || output > IS31FL_OUTPUT_COUNT) {
        return BADPARAM;
    }

    set_staged_value(bank, (uint8_t)(output - 1U), value);
    return OK;
}

static bool output_is_dirty(const register_bank_t *bank, uint8_t index,
                            bool rewrite_all)
{
    return rewrite_all
        || (bank->staged[staged_offset(bank, index)] != bank->device[index]);
}

/* Writes outputs first..last (zero-based) as one transaction that starts at
 * the first output's register and ends at the last output's value byte. */
static int write_run(const register_bank_t *bank, uint8_t first, uint8_t last)
{
    const uint8_t offset = staged_offset(bank, first);
    const uint8_t length =
        (uint8_t)((last - first) * bank->bytes_per_output + 1U);

    /* Even a failed transaction may have changed some registers. */
    if (bank->latches_with_update) {
        device.latch_pending = true;
    }

    const int rc = i2c_write_contiguous(
        IS31FL_I2C_ADDRESS, (uint8_t)(bank->first_register + offset),
        &bank->staged[offset], length);

    if (rc != OK) {
        *bank->device_known = false;
        return rc;
    }

    for (uint8_t index = first; index <= last; index++) {
        bank->device[index] = bank->staged[staged_offset(bank, index)];
    }

    return OK;
}

static int flush_bank(const register_bank_t *bank)
{
    const bool rewrite_all = !*bank->device_known;
    uint8_t index = 0U;

    while (index < IS31FL_OUTPUT_COUNT) {
        if (!output_is_dirty(bank, index, rewrite_all)) {
            index++;
            continue;
        }

        const uint8_t first = index;
        uint8_t last = index;

        for (uint8_t next = (uint8_t)(first + 1U);
             (next < IS31FL_OUTPUT_COUNT)
                 && (next <= last + IS31FL_FLUSH_MERGE_GAP + 1U);
             next++) {
            if (output_is_dirty(bank, next, rewrite_all)) {
                last = next;
            }
        }

        const int rc = write_run(bank, first, last);

        if (rc != OK) {
            return rc;
        }

        index = (uint8_t)(last + 1U);
    }

    *bank->device_known = true;
    return OK;
}

void is31fl_set_enabled(bool enabled)
{
    const bool drive_active_level = enabled
        ? (IS31FL_EN_ACTIVE_LEVEL != 0U)
        : (IS31FL_EN_ACTIVE_LEVEL == 0U);

    if (drive_active_level) {
        gpio_set(&is31fl_enable);
    } else {
        gpio_reset(&is31fl_enable);
    }

    device.enabled = enabled;
}

int is31fl_update(void)
{
    /* 49h: UPDATE only latches while SDB is high and SSD is set. */
    if (!device.initialised || !device.enabled) {
        return NOTREADY;
    }

    int rc = flush_bank(&pwm_bank);

    if ((rc == OK) && device.latch_pending) {
        rc = is31fl_write_byte(IS31FL_REG_UPDATE, 0x00U);

        if (rc == OK) {
            device.latch_pending = false;
        }
    }

    return rc;
}

void is31fl_refresh(void)
{
    device.pwm_known = false;
    device.scaling_known = false;
    device.global_current_known = false;
}

int is31fl_apply_scaling(void)
{
    /* 4Ah~6Dh take effect as they are written (Table 7), so this needs no
     * UPDATE and the device accepts it while SDB is low. */
    if (!device.initialised) {
        return NOTREADY;
    }

    return flush_bank(&scaling_bank);
}

int is31fl_set_global_current(uint8_t global_current)
{
    if (!device.initialised) {
        return NOTREADY;
    }
    if (device.global_current_known
        && (device.global_current == global_current)) {
        return OK;
    }

    const int rc = is31fl_write_byte(
        IS31FL_REG_GLOBAL_CURRENT, global_current);

    device.global_current = global_current;
    device.global_current_known = (rc == OK);

    return rc;
}

int is31fl_stage_all_pwm(uint8_t pwm)
{
    stage_all_values(&pwm_bank, pwm);

    return OK;
}

int is31fl_stage_output_pwm(uint8_t output, uint8_t pwm)
{
    return stage_output_value(&pwm_bank, output, pwm);
}

int is31fl_stage_all_scaling(uint8_t scaling)
{
    stage_all_values(&scaling_bank, scaling);

    return OK;
}

int is31fl_stage_output_scaling(uint8_t output, uint8_t scaling)
{
    return stage_output_value(&scaling_bank, output, scaling);
}

int is31fl_init(uint8_t global_current)
{
    device.initialised = false;
    /* The reset below returns every register to its default. */
    device.pwm_known = false;
    device.scaling_known = false;

    int rc = gpio_config(&is31fl_enable);

    if (rc == OK) {
        /* Assert the enable pin before I2C. */
        is31fl_set_enabled(true);
        rc = is31fl_write_byte(IS31FL_REG_RESET, 0x00U);
    }

    if (rc == OK) {
        stage_all_values(&scaling_bank, IS31FL_SCALING_FULL);
        rc = i2c_write_contiguous(
            IS31FL_I2C_ADDRESS, IS31FL_REG_SCALING_START,
            staged_scaling, (uint8_t)sizeof(staged_scaling));
    }
    if (rc == OK) {
        /* Clears the PWM_H bytes too, which 8-bit mode never writes again. */
        memset(staged_pwm, 0, sizeof(staged_pwm));
        rc = i2c_write_contiguous(
            IS31FL_I2C_ADDRESS, IS31FL_REG_PWM_START,
            staged_pwm, (uint8_t)sizeof(staged_pwm));
    }
    if (rc == OK) {
        rc = is31fl_write_byte(
            IS31FL_REG_GLOBAL_CURRENT, global_current);
    }
    if (rc == OK) {
        rc = is31fl_write_byte(
            IS31FL_REG_CONTROL, IS31FL_CONTROL_NORMAL_8BIT);
    }
    if (rc == OK) {
        rc = is31fl_write_byte(IS31FL_REG_UPDATE, 0x00U);
    }

    if (rc == OK) {
        memset(device_pwm, 0, sizeof(device_pwm));
        memset(device_scaling, IS31FL_SCALING_FULL, sizeof(device_scaling));
        device.pwm_known = true;
        device.scaling_known = true;
        device.latch_pending = false;
        device.global_current = global_current;
        device.global_current_known = true;
        device.initialised = true;
    }

    return rc;
}
