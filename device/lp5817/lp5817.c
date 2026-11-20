#include "lp5817.h"

#include <stdbool.h>
#include <string.h>

#include "product.h"
#include "i2c.h"
#include "rc.h"
#include "task.h"

_Static_assert(sizeof(lp5817_rgb_t) == 3U,
               "lp5817_rgb_t must be the three bytes of OUT0_DC..OUT2_DC");

static struct {
    bool initialised;
    bool adopted;
    lp5817_animation_t animation;
    uint8_t fade_code;
    bool full_phase;
    bool phase_started;
    TickType_t phase_started_at;
} state;

int lp5817_init(void)
{
    static const uint8_t config[] = {
        LP5817_CHIP_EN,                               /* CHIP_EN */
        0U,                                           /* DEV_CONFIG0: 25.5 mA */
        LP5817_OUT0_EN | LP5817_OUT1_EN | LP5817_OUT2_EN, /* DEV_CONFIG1 */
        0U,                                           /* DEV_CONFIG2: no fade */
        LP5817_OUT0_EXP_EN | LP5817_OUT1_EXP_EN | LP5817_OUT2_EXP_EN, /* DEV_CONFIG3 */
    };
    uint8_t reset = LP5817_RESET;
    uint8_t update = LP5817_UPDATE;
    uint8_t flag_clr = LP5817_FLAG_POR | LP5817_FLAG_TSD;
    int rc;

    memset(&state, 0, sizeof(state));

    rc = i2c_smbus_write_byte(LP5817_I2C_ADDRESS, LP5817_REG_RESET_CMD, &reset);
    if (rc != OK) {
        return rc;
    }

    rc = i2c_write_contiguous(LP5817_I2C_ADDRESS, LP5817_REG_CHIP_EN,
                              config, sizeof(config));
    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_write_byte(LP5817_I2C_ADDRESS, LP5817_REG_UPDATE_CMD,
                              &update);
    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_write_byte(LP5817_I2C_ADDRESS, LP5817_REG_FLAG_CLR,
                              &flag_clr);
    if (rc != OK) {
        return rc;
    }

    state.initialised = true;
    return OK;
}

int lp5817_read_flags(uint8_t *flags)
{
    uint8_t value;
    int rc;

    if (flags == NULL) {
        return BADPARAM;
    }

    rc = i2c_smbus_read_byte(LP5817_I2C_ADDRESS, LP5817_REG_FLAG, &value);
    if (rc != OK) {
        return rc;
    }

    *flags = value & (LP5817_FLAG_POR | LP5817_FLAG_TSD);
    return OK;
}

#define LP5817_RETRY_MS 100U
#define LP5817_FADE_CODE_UNKNOWN 0xFFU

/* The index is the DEV_CONFIG2 LED_FADE_TIME code. */
static const uint16_t fade_times_ms[16] = {
    0, 50, 100, 150, 200, 250, 300, 350, 400, 450, 500, 1000, 2000, 4000, 6000, 8000
};

static bool same_animation(const lp5817_animation_t *a, const lp5817_animation_t *b)
{
    return a->rgb.red == b->rgb.red && a->rgb.green == b->rgb.green &&
           a->rgb.blue == b->rgb.blue && a->on_ms == b->on_ms &&
           a->off_ms == b->off_ms && a->fade_ms == b->fade_ms;
}

int lp5817_show(const lp5817_animation_t *animation, TickType_t *ticks_to_next)
{
    uint8_t update = LP5817_UPDATE;
    const uint8_t codes = sizeof(fade_times_ms) / sizeof(fade_times_ms[0]);
    uint8_t code;
    uint8_t dev_config2;
    uint8_t pwm[3];
    TickType_t phase_ticks;
    TickType_t elapsed;
    TickType_t now;
    bool animated;
    int rc;

    if (ticks_to_next == NULL) {
        return BADPARAM;
    }

    /* Every failure below keeps this retry time; the two OK returns overwrite it. */
    *ticks_to_next = pdMS_TO_TICKS(LP5817_RETRY_MS);

    if (animation == NULL) {
        return BADPARAM;
    }

    for (code = 0U; code < codes; code++) {
        if (fade_times_ms[code] == animation->fade_ms) {
            break;
        }
    }
    if (code == codes) {
        return BADPARAM;
    }

    animated = animation->off_ms != 0U;
    if (animated && (pdMS_TO_TICKS(animation->on_ms) == 0U ||
                     pdMS_TO_TICKS(animation->off_ms) == 0U ||
                     animation->fade_ms > animation->on_ms ||
                     animation->fade_ms > animation->off_ms)) {
        return BADPARAM;
    }

    if (!state.initialised) {
        return NOTREADY;
    }

    now = xTaskGetTickCount();
    if (!state.adopted || !same_animation(animation, &state.animation)) {
        /* Once a write starts the chip may no longer match the adopted entry. */
        state.adopted = false;

        if (code != state.fade_code) {
            /* An error can follow an UPDATE the chip already took. */
            state.fade_code = LP5817_FADE_CODE_UNKNOWN;
            dev_config2 = (uint8_t)(code << LP5817_LED_FADE_TIME_SHIFT);
            if (code != 0U) {
                dev_config2 |= LP5817_OUT0_FADE_EN | LP5817_OUT1_FADE_EN |
                               LP5817_OUT2_FADE_EN;
            }

            rc = i2c_smbus_write_byte(LP5817_I2C_ADDRESS, LP5817_REG_DEV_CONFIG2,
                                      &dev_config2);
            if (rc != OK) {
                return rc;
            }

            rc = i2c_smbus_write_byte(LP5817_I2C_ADDRESS, LP5817_REG_UPDATE_CMD,
                                      &update);
            if (rc != OK) {
                return rc;
            }

            state.fade_code = code;
        }

        rc = i2c_write_contiguous(LP5817_I2C_ADDRESS, LP5817_REG_OUT0_DC,
                                  (const uint8_t *)&animation->rgb,
                                  sizeof(animation->rgb));
        if (rc != OK) {
            return rc;
        }

        state.animation = *animation;
        state.adopted = true;
        state.full_phase = true;
        state.phase_started = false;
    } else if (animated && state.phase_started &&
               (TickType_t)(now - state.phase_started_at) >=
                   pdMS_TO_TICKS(state.full_phase ? animation->on_ms : animation->off_ms)) {
        state.full_phase = !state.full_phase;
        state.phase_started = false;
    }

    if (!state.phase_started) {
        pwm[0] = state.full_phase ? 0xFFU : 0x00U;
        pwm[1] = pwm[0];
        pwm[2] = pwm[0];

        rc = i2c_write_contiguous(LP5817_I2C_ADDRESS, LP5817_REG_OUT0_MANUAL_PWM,
                                  pwm, sizeof(pwm));
        if (rc != OK) {
            return rc;
        }

        now = xTaskGetTickCount();
        state.phase_started = true;
        state.phase_started_at = now;
    }

    if (!animated) {
        *ticks_to_next = portMAX_DELAY;
        return OK;
    }

    phase_ticks = pdMS_TO_TICKS(state.full_phase ? animation->on_ms : animation->off_ms);
    elapsed = (TickType_t)(now - state.phase_started_at);
    *ticks_to_next = elapsed < phase_ticks ? phase_ticks - elapsed : 0U;
    return OK;
}
