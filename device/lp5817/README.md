# lp5817

Texas Instruments LP5817 3-channel RGB LED driver (datasheet SNVSCQ2A): a steady or blinking colour with optional fades. Built on: i2c.

## product.h

- `LP5817_I2C_ADDRESS`: 8-bit I2C write address 0x5A (the chip's fixed 7-bit 0x2D), any other stops the build; required.

## API

| Call | Does |
| --- | --- |
| `lp5817_init()` | Resets the chip, enables it in the fixed 25.5 mA range with all three outputs on the exponential curve, clears the POR and TSD flags and forgets any playing animation. |
| `lp5817_show(&animation, &ticks_to_next)` | Plays `*animation` and returns in `*ticks_to_next` the ticks until its current phase ends: `portMAX_DELAY` for a steady animation, 100 ms after any failure. |
| `lp5817_read_flags(&flags)` | Reports `LP5817_FLAG_POR` and `LP5817_FLAG_TSD` in `*flags`. |

## Use

- The chip also answers its broadcast address 0x68 (7-bit 0x34), so no other device on its bus may use 0x68.
- Call `lp5817_init()` and `lp5817_show()` from one task; any task may call `lp5817_read_flags()`.
- `lp5817_animation_t` fields:
  - `rgb`: DC value per output (red on OUT0, green on OUT1, blue on OUT2), 0.1 mA per step at full brightness.
  - `on_ms`, `off_ms`: the full and dark phases, repeated until another animation is shown. `off_ms` 0 makes it steady.
  - `fade_ms`: ramp time of each phase edge, 0 for a sharp edge.
- `fade_ms` is one of the chip's 16 times: 0, 50 to 500 in steps of 50, then 1000, 2000, 4000, 6000 and 8000. An animation with a nonzero `off_ms` needs each phase at least one tick long and a `fade_ms` no longer than either phase.
- Call `lp5817_show()` again after `*ticks_to_next` ticks: the phases advance only then.
- An animation equal to the one playing, compared field by field, keeps its phase. A different animation starts at once with its full phase.
- `lp5817_show()` returns `BADPARAM` for a null `animation` or `ticks_to_next`, a `fade_ms` outside the 16 times, or an animation that breaks the phase limits above, and `NOTREADY` until `lp5817_init()` succeeds. Any other failure is the I2C error code.
- `LP5817_FLAG_POR` means the chip reset: the LED is dark, so run `lp5817_init()` again. `LP5817_FLAG_TSD` is thermal shutdown. Both stay set until `lp5817_init()` clears them. A null `flags` returns `BADPARAM`.
