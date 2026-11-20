# lin

LIN bus node on the GD32E23x, as commander or responder, using this driver's own frame: a 4-byte header and a 3-byte payload. Built on: gpio.

## product.h

- `LIN_COMMANDER`: node mode; define exactly one of `LIN_COMMANDER` and `LIN_RESPONDER`.
- `LIN_RESPONDER`: node mode; see `LIN_COMMANDER`.
- `LIN_GPIO_PORT`: port of both bus pins; required.
- `LIN_TX_PIN`: TX pin, differs from `LIN_RX_PIN`; required.
- `LIN_RX_PIN`: RX pin; required.
- `LIN_TX_AF`: TX alternate function; required.
- `LIN_RX_AF`: RX alternate function; required.
- `LIN_USART_IRQ_PRIORITY`: USART interrupt priority, 0 to 3; required.
- `LIN_DMA_IRQ_PRIORITY`: DMA interrupt priority, 0 to 3; required.

## API

| Call | Does |
| --- | --- |
| `lin_init()` / `lin_init(type)` | Configures the pins, USART0 and DMA at 19200 baud 8N1. A commander passes `type`, the last byte of every header it sends. |
| `lin_register_task(task)` | Sets the task that receives `LIN_NOTIFY_HEADER` and `LIN_NOTIFY_FRAME`. |
| `lin_check_available()` | True if a break was seen less than `LIN_AVAILABLE_TIMEOUT_MS` (1000 ms) ago. |
| `lin_break_timed_out(timeout_ms)` | True if no break was seen for `timeout_ms`; before the first break it counts from `lin_init()`. |
| `lin_get_header(header)` | Copies the 4-byte header (sync 0x55, command, ID, type); true if the sync byte is good. |
| `lin_get_data(data)` | If the last frame's checksum is good, copies its 3-byte payload and returns true; otherwise returns false and copies nothing. |
| `lin_reply(data)` | Sends 3 payload bytes and their checksum; true only while the last header waits for its reply. |
| `lin_add_id(id)` | Commander: adds `id` to the poll schedule, which holds 16 IDs (`LIN_MAX_ID_COUNT`) and ignores duplicates. |
| `lin_start()` | Commander: starts the schedule; needs at least one ID. |
| `lin_poll()` | Commander: sends the header that is due and returns the ticks until the next one (`portMAX_DELAY` before `lin_start()`). Call it again after that many ticks. |

## Use

- The driver owns USART0, DMA channels 3 (TX) and 4 (RX), the DMA remap and the interrupt vectors `USART0_IRQHandler` and `DMA_Channel3_4_IRQHandler`, which `lin.c` defines: do not define them yourself.
- A bus has one commander. A node sends data only in reply to a header, with `lin_reply()`.
- One task, given to `lin_register_task()` after `lin_init()`, receives the notifications as FreeRTOS task-notification bits. On `LIN_NOTIFY_HEADER`, read `lin_get_header()` (command `LIN_COMMAND_DISCOVER` or `LIN_COMMAND_POLL`, then the ID) and either `lin_reply()` or stay silent. A commander's task also gets `LIN_NOTIFY_HEADER` for each poll header it sends. On `LIN_NOTIFY_FRAME`, another node's frame has arrived: read it with `lin_get_data()`. A node's own reply is never reported.
- Commander schedule: `LIN_DISCOVERY_START_DELAY_MS` (200 ms) after `lin_start()`, a discovery header goes out for each of the 256 IDs, `LIN_DISCOVERY_ID_DELAY_MS` (5 ms) apart. The commander's task gets no notification for these headers or their replies.
- Polling then sends every added ID once per `LIN_POLL_WINDOW_MS` (100 ms), spaced equally.
- `lin_poll()` busy-polls for the break to go out, then blocks for `LIN_BREAK_DELAY_MS` (1 ms).
- To share USART0 with `uart`, call `uart_deinit()` before `lin_init()`.
