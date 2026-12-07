#include "pwm.h"

#include <stddef.h>

#include "gd32e23x_rcu.h"
#include "product.h"
#include "rc.h"

#ifndef CLOCK_SYSTEM_HZ
#error "pwm requires CLOCK_SYSTEM_HZ in product.h"
#endif


/** Enables the clock of a PWM timer, or returns BADPARAM for any other timer. */
static int pwm_enable_clock(uint32_t timer)
{
    switch (timer) {
    case TIMER0:
        rcu_periph_clock_enable(RCU_TIMER0);
        return OK;
    case TIMER2:
        rcu_periph_clock_enable(RCU_TIMER2);
        return OK;
    case TIMER13:
        rcu_periph_clock_enable(RCU_TIMER13);
        return OK;
    case TIMER14:
        rcu_periph_clock_enable(RCU_TIMER14);
        return OK;
    case TIMER15:
        rcu_periph_clock_enable(RCU_TIMER15);
        return OK;
    case TIMER16:
        rcu_periph_clock_enable(RCU_TIMER16);
        return OK;
    default:
        return BADPARAM;
    }
}

/** The number of output channels of a PWM timer, 0 for any other timer. */
static uint16_t pwm_channel_count(uint32_t timer)
{
    switch (timer) {
    case TIMER0:
    case TIMER2:
        return 4U;
    case TIMER14:
        return 2U;
    case TIMER13:
    case TIMER15:
    case TIMER16:
        return 1U;
    default:
        return 0U;
    }
}

int pwm_init(pwm_t *pwm)
{
    timer_parameter_struct parameters;
    timer_oc_parameter_struct output;

    if ((pwm == NULL) || (pwm->period == 0U) || (pwm->duty > pwm->period) ||
        (pwm->channel >= pwm_channel_count(pwm->timer))) {
        return FAULT;
    }
    if (pwm_enable_clock(pwm->timer) < 0) {
        return FAULT;
    }

    /* The channel first: PWM mode 0, active high, at the caller's duty.
     * Normal PWM needs the compare shadow: a new duty loads at the next update
     * event, so a cycle never sees half of a change. */
    timer_channel_output_shadow_config(pwm->timer, pwm->channel, TIMER_OC_SHADOW_ENABLE);
    timer_channel_output_mode_config(pwm->timer, pwm->channel, TIMER_OC_MODE_PWM0);
    timer_channel_output_pulse_value_config(pwm->timer, pwm->channel, pwm->duty);

    timer_channel_output_struct_para_init(&output);
    output.outputstate = TIMER_CCX_ENABLE;
    output.ocpolarity  = TIMER_OC_POLARITY_HIGH;
    timer_channel_output_config(pwm->timer, pwm->channel, &output);

    /* Then the counter. No timer_deinit(): it resets the whole timer, which
     * would undo the channels already set up on it. timer_init() writes only
     * the counter settings and ends with an update event, which restarts the
     * counter and loads the shadow registers, so the caller's duty is in
     * effect from here on, even on a channel that was running. */
    timer_struct_para_init(&parameters);
    parameters.prescaler = pwm->prescaler;
    parameters.period    = (uint32_t)pwm->period - 1U;   /* the largest counter value */
    timer_init(pwm->timer, &parameters);
    timer_auto_reload_shadow_enable(pwm->timer);

    /* TIMER0 and TIMER14 to TIMER16 keep every channel output off until the
     * primary output is enabled (POEN in TIMERx_CCHP). */
    if ((pwm->timer == TIMER0) || (pwm->timer == TIMER14) ||
        (pwm->timer == TIMER15) || (pwm->timer == TIMER16)) {
        timer_primary_output_config(pwm->timer, ENABLE);
    }

    timer_enable(pwm->timer);

    pwm->frequency_hz = (uint32_t)CLOCK_SYSTEM_HZ /
                        (((uint32_t)pwm->prescaler + 1U) * pwm->period);
    return (int)pwm->frequency_hz;
}

int pwm_set_duty(pwm_t *pwm, uint32_t duty)
{
    if ((pwm == NULL) || (duty > pwm->period)) {
        return BADPARAM;
    }

    /* PWM mode 0 holds the output high while the counter is below the duty,
     * so duty == period (one above the largest counter value) is always high. */
    timer_channel_output_pulse_value_config(pwm->timer, pwm->channel, duty);
    pwm->duty = (uint16_t)duty;
    return OK;
}

int pwm_set_duty_percent(pwm_t *pwm, uint32_t percent)
{
    if ((pwm == NULL) || (percent > 100U)) {
        return BADPARAM;
    }
    return pwm_set_duty(pwm, (uint32_t)pwm->period * percent / 100U);
}

int pwm_set_low(pwm_t *pwm)
{
    return pwm_set_duty(pwm, 0U);
}

int pwm_set_high(pwm_t *pwm)
{
    if (pwm == NULL) {
        return BADPARAM;
    }
    return pwm_set_duty(pwm, (uint32_t)pwm->period);
}
