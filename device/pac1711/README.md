# pac1711

Microchip PAC1711 power monitor over I2C: bus voltage, shunt voltage and power from a single-shot, eight-sample acquisition. Built on: i2c.

## product.h

None.

## API

| Call | Does |
| --- | --- |
| `pac1711_init(address)` | Blocks 20 ms for power-up, enters Sleep and blocks 125 ms, selects unipolar ranges and Single-shot Awake Average mode (8 samples), then issues the first Refresh, which starts an acquisition without waiting for it. `NOTREADY` if the part is not in its default manual-refresh, no-byte-count state. |
| `pac1711_refresh(address, reset_accumulator)` | Sends Refresh (`true`) or Refresh_V (`false`): snapshots the preceding acquisition and triggers the next. |
| `pac1711_read(address, &out)` | Reads the snapshot into `pac1711_measurements_t`: 12-bit averages of bus voltage (42 V full scale) and shunt voltage (100 mV full scale) and a 24-bit power code. |
| `pac1711_snapshot_read(address, &out)` | Reads the sample count, power accumulator, averages and maximum codes of the frozen snapshot. |
| `pac1711_configuration_check(address, acknowledge_reset)` | Verifies identity, the eight-sample unipolar configuration and zero presets without triggering a conversion; `NOTREADY` on a difference or a detected reset, unless `acknowledge_reset` clears the reset flag. |

## Use

- `address` is a call parameter in the I2C driver's 8-bit write-address format (even, 0x10 to 0xEE); anything else returns `BADPARAM`.
- Call these functions from a task, after `i2c_init()`. Run each device's refresh, wait and read sequence from one task.
- Neither `pac1711_refresh()` nor `pac1711_read()` waits for a conversion or detects a fresh one. Wait for the preceding acquisition to end before a new trigger, and for the refresh transfer before reading (datasheet section 4.9 timing, including initial wake-up). `OK` from a read means the transfer succeeded.
- `power_raw` is the latest VBUS x VSENSE sample pair, not an average. All results are raw codes: apply the full scales and the shunt resistance yourself.
- Reinitialise with `pac1711_init()` after a device reset or a failed I2C transfer.
