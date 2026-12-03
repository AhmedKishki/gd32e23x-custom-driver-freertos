#pragma once

#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"
#include "gd32e23x_exti.h"
#include "gpio.h"

/* Routes the input pin to its EXTI line and enables the line's interrupt
 * vector at EXTI_IRQ_PRIORITY, with the line disarmed. Once armed by
 * exti_pin_arm(), the next edge of the given trigger (EXTI_TRIG_FALLING,
 * EXTI_TRIG_RISING or EXTI_TRIG_BOTH) disarms the line and notifies task with
 * notify_bits as FreeRTOS task-notification bits. Call from a task. Returns
 * BADPARAM for a pin that is not one GPIO_PIN_x of GPIOA, GPIOB, GPIOC or
 * GPIOF. */
int exti_pin_init(const gpio_t *gpio, exti_trig_type_enum trigger,
                  TaskHandle_t task, uint32_t notify_bits);

/* Drops an edge seen while the line was disarmed and arms it for the next
 * one. An edge between the caller's last read of the pin and this call may be
 * dropped, so read the pin again afterwards. Call from a task. */
void exti_pin_arm(const gpio_t *gpio);
