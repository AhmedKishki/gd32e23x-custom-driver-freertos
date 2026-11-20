# fxl6408

onsemi FXL6408 8-bit I/O expander over I2C, driving two active-low RGB LEDs from its output register. Built on: i2c.

## product.h

- `FXL6408_I2C_ADDRESS`: 8-bit I2C write address, even; required.
- `FXL6408_CFG_DIRECTION`: IODIR register byte, a set bit makes the pin an output, bits 0 to 5 set for the LEDs; required.
- `FXL6408_CFG_HIGHZ`: HIGHZ register byte, a set bit makes the output high-impedance, bits 0 to 5 clear for the LEDs; required.

## API

| Call | Does |
| --- | --- |
| `fxl6408_init()` | Writes the IODIR and HIGHZ registers from the settings above, then switches both LEDs off. |
| `fxl6408_write_output(output)` | Writes the OUTSTATE register; returns `OK` without a bus transfer when `output` equals the last value written. |

## Use

- Build `output` from one `FXL_LEFT_<colour>` and one `FXL_RIGHT_<colour>`, for example `FXL_LEFT_RED | FXL_RIGHT_GREEN`. `<colour>` is `RED`, `GREEN`, `BLUE`, `YELLOW`, `CYAN`, `MAGENTA`, `WHITE` or `OFF`. The left LED sits on bits 0 to 2 and the right on bits 3 to 5, both active low.
- Call `fxl6408_init()` after `i2c_init()`, and again after the part loses power: it resets the driver's memory of the last output.
- Call from one task: the driver takes no lock.
