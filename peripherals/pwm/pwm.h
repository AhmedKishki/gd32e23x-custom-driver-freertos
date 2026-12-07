#pragma once

#include <stdint.h>

#include "gd32e23x_timer.h"

/* One PWM output: a channel of a timer. The timer's counter counts from 0 to
 * period - 1 and wraps, at CLOCK_SYSTEM_HZ / (prescaler + 1) counts per
 * second, so one PWM cycle is period counts. The channels of one timer share
 * its counter: every pwm_t on that timer must use the same prescaler and
 * period. duty set before pwm_init() is the starting duty; after that only
 * the pwm_* calls write duty. Only the pwm_* calls write frequency_hz. */
typedef struct {
    uint32_t timer;          /* TIMER0, TIMER2, TIMER13, TIMER14, TIMER15 or TIMER16 */
    uint16_t channel;        /* TIMER_CH_x: TIMER0 and TIMER2 0 to 3, TIMER14 0 and 1, TIMER13, TIMER15 and TIMER16 0 */
    uint16_t prescaler;      /* 0 to 65535: the counter clock is divided by prescaler + 1 */
    uint16_t period;         /* 1 to 65535: counts per PWM cycle, the largest counter value + 1 */
    uint16_t duty;           /* counts high per cycle: 0 always low, period always high */
    uint32_t frequency_hz;   /* PWM frequency in whole Hz, rounded down */
} pwm_t;

/* Sets the channel to PWM mode 0, active high, with the duty in pwm->duty,
 * then enables the timer's clock, loads prescaler and period, which restarts
 * the counter from 0, and runs the counter. On TIMER0 and TIMER14 to TIMER16
 * it also enables the primary output, without which their channels stay off.
 * pwm->duty is in effect when it returns, also on a channel that was running.
 * Stores the PWM frequency in pwm->frequency_hz. The timer's other channels
 * keep their setup. Returns the frequency in whole Hz, rounded down, or FAULT
 * without touching the timer for a null pwm, a timer not listed in pwm_t, a
 * channel the timer does not have, a period of 0 or a duty above the period. */
int pwm_init(pwm_t *pwm);

/* Sets duty counts high per cycle, from 0 (always low) to the period (always
 * high), from the next cycle on. Returns BADPARAM for a null pwm or a duty
 * above the period. */
int pwm_set_duty(pwm_t *pwm, uint32_t duty);

/* Sets the duty to period * percent / 100 counts, rounded down: 0 always low,
 * 100 always high. Returns BADPARAM for a null pwm or a percent above 100. */
int pwm_set_duty_percent(pwm_t *pwm, uint32_t percent);

/* Sets duty 0: the output stays low. Returns BADPARAM for a null pwm. */
int pwm_set_low(pwm_t *pwm);

/* Sets duty to the period: the output stays high. Returns BADPARAM for a null
 * pwm. */
int pwm_set_high(pwm_t *pwm);
