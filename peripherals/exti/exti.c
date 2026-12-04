#include "exti.h"

#include <stddef.h>

#include "gd32e23x_misc.h"
#include "gd32e23x_rcu.h"
#include "gd32e23x_syscfg.h"
#include "rc.h"

#if !defined(EXTI_IRQ_PRIORITY)
#error "exti requires EXTI_IRQ_PRIORITY in product.h"
#endif

/* EXTI has one line per pin number, shared by the ports. GPIO_PIN_x and EXTI
 * line x are both BIT(x). */
#define EXTI_LINE_COUNT     16U

/* Who each line notifies, and with which bits. */
static TaskHandle_t line_task[EXTI_LINE_COUNT];
static uint32_t line_notify_bits[EXTI_LINE_COUNT];

/** The EXTI source of a port, or BADPARAM for a port EXTI cannot route. */
static int exti_port_source(uint32_t port)
{
    switch (port) {
    case GPIOA:
        return EXTI_SOURCE_GPIOA;
    case GPIOB:
        return EXTI_SOURCE_GPIOB;
    case GPIOC:
        return EXTI_SOURCE_GPIOC;
    case GPIOF:
        return EXTI_SOURCE_GPIOF;
    default:
        return BADPARAM;
    }
}

/** The interrupt vector that serves an EXTI line. */
static IRQn_Type exti_vector(uint8_t line)
{
    if (line <= 1U) {
        return EXTI0_1_IRQn;
    }
    if (line <= 3U) {
        return EXTI2_3_IRQn;
    }
    return EXTI4_15_IRQn;
}

int exti_pin_init(const gpio_t *gpio, exti_trig_type_enum trigger,
                  TaskHandle_t task, uint32_t notify_bits)
{
    const int port_source = exti_port_source(gpio->port);
    const bool one_pin = (gpio->pin != 0U) && ((gpio->pin & (gpio->pin - 1U)) == 0U) &&
                         (gpio->pin < (1UL << EXTI_LINE_COUNT));

    if ((port_source < 0) || !one_pin) {
        return BADPARAM;
    }

    const uint8_t line = (uint8_t)__builtin_ctz(gpio->pin);
    const exti_line_enum exti_line = (exti_line_enum)gpio->pin;

    rcu_periph_clock_enable(RCU_CFGCMP);

    taskENTER_CRITICAL();
    line_task[line] = task;
    line_notify_bits[line] = notify_bits;
    syscfg_exti_line_config((uint8_t)port_source, line);
    exti_init(exti_line, EXTI_INTERRUPT, trigger);
    exti_interrupt_disable(exti_line);
    exti_interrupt_flag_clear(exti_line);
    taskEXIT_CRITICAL();

    nvic_irq_enable(exti_vector(line), EXTI_IRQ_PRIORITY);
    return OK;
}

void exti_pin_arm(const gpio_t *gpio)
{
    const exti_line_enum exti_line = (exti_line_enum)gpio->pin;

    taskENTER_CRITICAL();
    exti_interrupt_flag_clear(exti_line);
    exti_interrupt_enable(exti_line);
    taskEXIT_CRITICAL();
}

/** Disarms every armed line from first_line to last_line that saw its edge
 *  and notifies its task. */
static void exti_serve_lines(uint8_t first_line, uint8_t last_line)
{
    const uint32_t armed_and_pending = EXTI_PD & EXTI_INTEN;
    BaseType_t task_woken = pdFALSE;

    for (uint8_t line = first_line; line <= last_line; line++) {
        const uint32_t line_mask = 1UL << line;

        if ((armed_and_pending & line_mask) != 0U) {
            exti_interrupt_flag_clear((exti_line_enum)line_mask);
            exti_interrupt_disable((exti_line_enum)line_mask);
            if (line_task[line] != NULL) {
                (void)xTaskNotifyFromISR(line_task[line], line_notify_bits[line],
                                         eSetBits, &task_woken);
            }
        }
    }

    portYIELD_FROM_ISR(task_woken);
}

void EXTI0_1_IRQHandler(void)
{
    exti_serve_lines(0U, 1U);
}

void EXTI2_3_IRQHandler(void)
{
    exti_serve_lines(2U, 3U);
}

void EXTI4_15_IRQHandler(void)
{
    exti_serve_lines(4U, 15U);
}
