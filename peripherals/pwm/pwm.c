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

int pwm_timer_init(const pwm_timer_t *timer)
{
    timer_parameter_struct parameters;

    if ((timer == NULL) || (timer->period == 0U)) {
        return FAULT;
    }
    if (pwm_enable_clock(timer->timer) < 0) {
        return FAULT;
    }

    timer_deinit(timer->timer);

    timer_struct_para_init(&parameters);
    parameters.prescaler = timer->prescaler;
    parameters.period    = (uint32_t)timer->period - 1U;   /* the largest counter value */
    timer_init(timer->timer, &parameters);
    timer_auto_reload_shadow_enable(timer->timer);

    /* TIMER14 to TIMER16 keep every channel output off until the primary
     * output is enabled (POEN in TIMERx_CCHP). */
    if ((timer->timer == TIMER14) || (timer->timer == TIMER15) || (timer->timer == TIMER16)) {
        timer_primary_output_config(timer->timer, ENABLE);
    }

    timer_enable(timer->timer);
    return OK;
}

int pwm_init(pwm_t *pwm)
{
    timer_oc_parameter_struct output;

    if ((pwm == NULL) || (pwm->timer == NULL) ||
        (pwm->channel >= pwm_channel_count(pwm->timer->timer))) {
        return FAULT;
    }

    const uint32_t timer = pwm->timer->timer;

    /* Normal PWM needs the compare shadow: a new duty loads at the next
     * update event, so a cycle never sees half of a change. */
    timer_channel_output_shadow_config(timer, pwm->channel, TIMER_OC_SHADOW_ENABLE);
    timer_channel_output_mode_config(timer, pwm->channel, TIMER_OC_MODE_PWM0);
    timer_channel_output_pulse_value_config(timer, pwm->channel, 0U);

    timer_channel_output_struct_para_init(&output);
    output.outputstate = TIMER_CCX_ENABLE;
    output.ocpolarity  = TIMER_OC_POLARITY_HIGH;
    timer_channel_output_config(timer, pwm->channel, &output);

    pwm->duty = 0U;
    pwm->frequency_hz = (uint32_t)CLOCK_SYSTEM_HZ /
                        (((uint32_t)pwm->timer->prescaler + 1U) * pwm->timer->period);
    return (int)pwm->frequency_hz;
}

int pwm_set_duty(pwm_t *pwm, uint32_t duty)
{
    if ((pwm == NULL) || (pwm->timer == NULL) || (duty > pwm->timer->period)) {
        return BADPARAM;
    }

    /* PWM mode 0 holds the output high while the counter is below the duty,
     * so duty == period (one above the largest counter value) is always high. */
    timer_channel_output_pulse_value_config(pwm->timer->timer, pwm->channel, duty);
    pwm->duty = (uint16_t)duty;
    return OK;
}

int pwm_set_duty_percent(pwm_t *pwm, uint32_t percent)
{
    if ((pwm == NULL) || (pwm->timer == NULL) || (percent > 100U)) {
        return BADPARAM;
    }
    return pwm_set_duty(pwm, (uint32_t)pwm->timer->period * percent / 100U);
}

int pwm_set_low(pwm_t *pwm)
{
    return pwm_set_duty(pwm, 0U);
}

int pwm_set_high(pwm_t *pwm)
{
    if ((pwm == NULL) || (pwm->timer == NULL)) {
        return BADPARAM;
    }
    return pwm_set_duty(pwm, (uint32_t)pwm->timer->period);
}
