#pragma once

#include <stdint.h>

#include "gd32e23x_timer.h"

/* A timer running PWM. Its counter counts from 0 to period - 1 and wraps, at
 * CLOCK_SYSTEM_HZ / (prescaler + 1) counts per second, so one PWM cycle is
 * period counts. Every channel of the timer shares this frequency. */
typedef struct {
    uint32_t timer;          /* TIMER2, TIMER13, TIMER14, TIMER15 or TIMER16 */
    uint16_t prescaler;      /* 0 to 65535: the counter clock is divided by prescaler + 1 */
    uint16_t period;         /* 1 to 65535: counts per PWM cycle, the largest counter value + 1 */
} pwm_timer_t;

/* One PWM output: a channel of a timer set up by pwm_timer_init(). Only the
 * pwm_* calls write duty and frequency_hz. */
typedef struct {
    const pwm_timer_t *timer;
    uint16_t channel;        /* TIMER_CH_x: TIMER2 0 to 3, TIMER14 0 and 1, TIMER13, TIMER15 and TIMER16 0 */
    uint16_t duty;           /* counts high per cycle: 0 always low, period always high */
    uint32_t frequency_hz;   /* PWM frequency in whole Hz, rounded down */
} pwm_t;

/* Enables the timer's clock, resets the whole timer, loads prescaler and
 * period and starts the counter. On TIMER14 to TIMER16 it also enables the
 * primary output, without which their channels stay off. Returns OK, or FAULT
 * without touching the timer for a null timer, a timer not listed in
 * pwm_timer_t or a period of 0. */
int pwm_timer_init(const pwm_timer_t *timer);

/* Sets the channel to PWM mode 0, active high, with duty 0, and stores the
 * PWM frequency in pwm->frequency_hz. Call after pwm_timer_init() of its
 * timer. Returns the frequency in whole Hz, rounded down, or FAULT without
 * touching the channel for a null pwm or timer, or a channel the timer does
 * not have. */
int pwm_init(pwm_t *pwm);

/* Sets duty counts high per cycle, from 0 (always low) to the timer's period
 * (always high), from the next cycle on. Returns BADPARAM for a null pwm or a
 * duty above the period. */
int pwm_set_duty(pwm_t *pwm, uint32_t duty);

/* Sets the duty to period * percent / 100 counts, rounded down: 0 always low,
 * 100 always high. Returns BADPARAM for a null pwm or a percent above 100. */
int pwm_set_duty_percent(pwm_t *pwm, uint32_t percent);

/* Sets duty 0: the output stays low. Returns BADPARAM for a null pwm. */
int pwm_set_low(pwm_t *pwm);

/* Sets duty to the period: the output stays high. Returns BADPARAM for a null
 * pwm. */
int pwm_set_high(pwm_t *pwm);
