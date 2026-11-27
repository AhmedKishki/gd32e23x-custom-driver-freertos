# uart

Polled UART transport on the GD32E23x: 57600 baud, 8N1, with an optional receive interrupt. Built on: gpio.

## product.h

- `UART_PERIPH`: USART0 or USART1; required.
- `UART_RCU`: clock of that USART; required.
- `UART_GPIO_PORT`: port of both pins; required.
- `UART_TX_PIN`: TX pin, differs from `UART_RX_PIN`; required.
- `UART_RX_PIN`: RX pin; required.
- `UART_TX_AF`: TX alternate function; required.
- `UART_RX_AF`: RX alternate function; required.

## API

| Call | Does |
| --- | --- |
| `uart_is_detected()` | Sets both pins as pulled-down inputs and returns true if both read high. |
| `uart_init()` | Enables the clock, configures the pins and resets and configures the USART. |
| `uart_deinit()` | Runs `uart_rx_interrupt_disable()`, then `uart_peripheral_deinit()`. |
| `uart_peripheral_deinit()` | Disables and resets the USART only. |
| `uart_write(data, length)` | Sends the bytes and returns when the last one has left. |
| `uart_print_string(string)` / `uart_print_unsigned_int(value)` / `uart_print_int(value)` | Send a string or a decimal number the same way. |
| `uart_write_rx_irq_masked(data, length)` | Masks the RX interrupt, writes, then enables it again, even if it was off. |
| `uart_read(&byte)` | Returns true and the byte if one has arrived; never waits. |
| `uart_read_from_rx_interrupt(&byte)` | The same, for the receive interrupt handler: true only if that interrupt flag is set. |
| `uart_read_timeout(&byte)` | Busy-polls for a byte over 1000 x 1000 empty loop iterations, so the time depends on the clock; false if none arrives. |
| `uart_rx_interrupt_enable(priority)` | Enables the receive interrupt and its NVIC line at `priority`. |
| `uart_rx_interrupt_disable()` | Disables the receive interrupt and its NVIC line. |
| `uart_clear_errors()` | Clears the framing and overrun error flags. |

## Use

- The driver owns the `UART_PERIPH` USART and its NVIC line. It uses no DMA and no FreeRTOS, so it also builds bare-metal.
- For the receive interrupt, define `USART0_IRQHandler` or `USART1_IRQHandler` and call `uart_read_from_rx_interrupt()` in it. With `lin` linked, `USART0_IRQHandler` is lin's, so the receive interrupt works only on USART1.
- Call `uart_is_detected()` before `uart_init()`: it leaves the pins as inputs.
- To hand the USART to `lin`, call `uart_deinit()` before `lin_init()`. `uart_init()` takes it back.
- Call from one task: the driver takes no lock.
