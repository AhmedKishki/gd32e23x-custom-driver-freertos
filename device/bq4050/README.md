# bq4050

Texas Instruments BQ4050 battery gauge over SMBus: standard SBS reads and Manufacturer Access (MAC) commands (TI document SLUUAQ3A). Built on: i2c.

## product.h

- `BQ4050_I2C_ADDRESS`: 8-bit I2C write address, even; required.

## API

| Call | Does |
| --- | --- |
| `bq_sbs_read_byte(cmd, out)` | Reads one byte of SBS command `cmd`. |
| `bq_sbs_read_word(cmd, out)` | Reads a word into `out[2]`, low byte first. |
| `bq_read_u16(cmd, &value)` | Reads a word and returns it in host order. |
| `bq_sbs_read_block(cmd, out, len)` | Reads `len` bytes of a block command; `I2C_ERR_PROTOCOL` if the gauge announces fewer. |
| `bq_mac_cmd(cmd)` | Sends a MAC command that carries no data. |
| `bq_mac_read(cmd, out, len)` | Sends MAC `cmd` and reads `len` bytes of the answer (32 at most); `FAULT` if the echoed command differs. |
| `bq_mac_write(cmd, data, len)` | Sends MAC `cmd` with `len` data bytes (32 at most). |
| `bq_calibrate_start()` | Enters calibration mode if `ManufacturingStatus()` shows it off. |
| `bq_calibrate_stop()` | Leaves calibration mode if it is on. |

## Use

- The header carries the SBS command codes (`BQ4050_CMD_*`), the MAC codes (`BQ4050_MAC_*`) and the `BatteryStatus()` masks (`BQ4050_BS_*`).
- MAC commands not marked `[SEALED]` in `bq4050.h` need an unsealed gauge.
- A MAC read is two I2C transactions: make MAC calls from one task.
- Keep `I2C_SPEED_HZ` at its default 100000 unless the gauge's 400 kHz mode is enabled. This driver does not enable it.
