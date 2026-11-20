#include "gpio.h"
#include "rc.h"


int gpio_enable_clock(const gpio_t *gpio)
{
    switch (gpio->port) {
    case GPIOA:
        rcu_periph_clock_enable(RCU_GPIOA);
        return OK;
    case GPIOB:
        rcu_periph_clock_enable(RCU_GPIOB);
        return OK;
    case GPIOC:
        rcu_periph_clock_enable(RCU_GPIOC);
        return OK;
    case GPIOF:
        rcu_periph_clock_enable(RCU_GPIOF);
        return OK;
    default:
        return BADPARAM;
    }
}

void gpio_configure_mode(const gpio_t *gpio)
{
    gpio_mode_set(gpio->port, gpio->mode, gpio->pupd, gpio->pin);
}

void gpio_configure_mode_as(const gpio_t *gpio, uint32_t mode,
                            uint32_t pupd)
{
    gpio_mode_set(gpio->port, mode, pupd, gpio->pin);
}

void gpio_configure_output(const gpio_t *gpio)
{
    gpio_output_options_set(gpio->port, gpio->otype, gpio->speed, gpio->pin);
}

void gpio_configure_af(const gpio_t *gpio)
{
    if (gpio->af >= 0) {
        gpio_af_set(gpio->port, (uint32_t)gpio->af, gpio->pin);
    }
}

int gpio_config(const gpio_t *gpio)
{
    const int rc = gpio_enable_clock(gpio);

    if (rc != OK) {
        return rc;
    }

    gpio_configure_mode(gpio);

    if (gpio->mode == GPIO_MODE_AF) {
        gpio_configure_output(gpio);
        gpio_configure_af(gpio);
    } else if (gpio->mode == GPIO_MODE_OUTPUT) {
        gpio_configure_output(gpio);
    }

    return OK;
}

void gpio_set(const gpio_t *gpio)
{
    gpio_bit_set(gpio->port, gpio->pin);
}

void gpio_reset(const gpio_t *gpio)
{
    gpio_bit_reset(gpio->port, gpio->pin);
}

void gpio_toggle(const gpio_t *gpio)
{
    gpio_bit_toggle(gpio->port, gpio->pin);
}

bool gpio_read(const gpio_t *gpio)
{
    return gpio_input_bit_get(gpio->port, gpio->pin) == SET;
}
