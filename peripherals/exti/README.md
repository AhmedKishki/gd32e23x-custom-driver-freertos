# exti

GPIO pin interrupts on the GD32E23x through EXTI lines 0 to 15: an edge on a pin wakes a task. Built on: gpio.

## product.h

- `EXTI_IRQ_PRIORITY`: priority of the three EXTI vectors, 0 to 3; the interrupt calls FreeRTOS, so it must be numerically at or above `configMAX_SYSCALL_INTERRUPT_PRIORITY`; required.

## API

| Call | Does |
| --- | --- |
| `exti_pin_init(&pin, trigger, task, notify_bits)` | Routes the pin to its EXTI line for `EXTI_TRIG_FALLING`, `EXTI_TRIG_RISING` or `EXTI_TRIG_BOTH`, sets who the line notifies, and leaves the line disarmed. Returns `BADPARAM` for a pin that is not one `GPIO_PIN_x` of GPIOA, GPIOB, GPIOC or GPIOF. |
| `exti_pin_arm(&pin)` | Drops an edge seen while disarmed and arms the line. |

## Use

- The driver owns EXTI lines 0 to 15, the pin-to-line routing in SYSCFG and the interrupt vectors `EXTI0_1_IRQHandler`, `EXTI2_3_IRQHandler` and `EXTI4_15_IRQHandler`, which `exti.c` defines: do not define them yourself.
- EXTI has one line per pin number, so GPIOA pin 5 and GPIOB pin 5 cannot both have an edge interrupt.
- Configure the pin as an input with `gpio_config()` first. Call `exti_pin_init()` once per pin and `exti_pin_arm()` from tasks.
- An armed line fires once: the edge disarms it and notifies the task with `notify_bits` (`eSetBits`). Bounce after that edge does not interrupt. Arm the line again when the pin is at rest.
- `exti_pin_arm()` drops an edge that came while the line was disarmed. Read the pin once more after arming, so an edge between that read and the arm is not missed.
