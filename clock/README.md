# clock

The GD32E23x system clock tree: oscillator, PLL, bus prescalers and flash wait states. Built on: none.

## product.h

- `CLOCK_SYSTEM_HZ`: system clock in Hz; required; `72000000UL` is the only value implemented, any other stops the build.

## API

| Call | Does |
| --- | --- |
| `clock_init()` | Resets the clock tree, runs the system clock at `CLOCK_SYSTEM_HZ` from the 8 MHz internal oscillator halved and multiplied by 18 in the PLL, with every bus at the system clock and 2 flash wait states, and updates `SystemCoreClock`. |

## Use

- Call it once at start-up, before configuring any peripheral.
- If the oscillator or the PLL is not ready after a bounded wait, it stops in an endless loop.
