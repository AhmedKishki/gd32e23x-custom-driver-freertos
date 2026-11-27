# gpio

Pin configuration and control for GPIOA, GPIOB, GPIOC and GPIOF of the GD32E23x. Built on: none.

## product.h

None.

## API

| Call | Does |
| --- | --- |
| `gpio_config(&pin)` | Enables the port clock, sets mode and pull, then output type and speed (output and AF modes) and the alternate function (AF mode). |
| `gpio_enable_clock(&pin)` | Enables the port clock. |
| `gpio_configure_mode(&pin)` | Sets mode and pull from the descriptor. |
| `gpio_configure_output(&pin)` | Sets output type and speed from the descriptor. |
| `gpio_configure_af(&pin)` | Sets the alternate function; does nothing when `af` is negative. |
| `gpio_configure_mode_as(&pin, mode, pupd)` | Sets another mode and pull on the pin, leaving the descriptor unchanged. |
| `gpio_set(&pin)` / `gpio_reset(&pin)` / `gpio_toggle(&pin)` | Drives the pin high, low, or flips it. |
| `gpio_read(&pin)` | Returns true when the input reads high. |
| `GPIO_APPLY(&pin, level, polarity)` | Drives the pin to the logical `level` (1 is on): `polarity` 1 means high is on, 0 means high is off. |

## Use

- A pin is a `gpio_t` descriptor whose fields take GD32 library constants:
  - `port`: `GPIOA`, `GPIOB`, `GPIOC` or `GPIOF`. `gpio_config()` and `gpio_enable_clock()` return `BADPARAM` for any other.
  - `pin`: `GPIO_PIN_x`.
  - `mode`: `GPIO_MODE_*`.
  - `pupd`: `GPIO_PUPD_*`.
  - `otype`: `GPIO_OTYPE_*`.
  - `speed`: `GPIO_OSPEED_*`.
  - `af`: `GPIO_AF_x`, or -1 for none.
- Descriptors are only read, so they may be `const`.
- Most callers use `gpio_config()` for the whole setup.
- To write the registers in another order, call the steps (`gpio_enable_clock()`, `gpio_configure_af()`, `gpio_configure_mode()`, `gpio_configure_output()`) yourself.
- A pin whose role changes at run time uses `gpio_configure_mode_as()`.
- The driver takes no lock.
