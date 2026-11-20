# pac1921

Microchip PAC1921 power monitor over I2C, with its READ/INT pin controlling the integration: bus voltage, shunt current and power. Built on: gpio, i2c.

## product.h

- `PAC1921_I2C_ADDRESS`: 8-bit I2C write address, even; required.
- `PAC1921_READ_INT_GPIO_PORT`: port of the READ/INT pin; required.
- `PAC1921_READ_INT_GPIO_PIN`: READ/INT pin; required.
- `PAC1921_DI_GAIN_CODE`: current gain code, 0 to 7; required.
- `PAC1921_DV_GAIN_CODE`: voltage gain code, 0 to 5; required.
- `PAC1921_RSENSE_UOHM`: shunt resistance in micro-ohms, nonzero; required.
- `PAC1921_DESIGN_MAX_CURRENT_MA`: largest current to measure in mA, within the gain range; required.
- `PAC1921_DESIGN_MAX_POWER_MW`: largest power to measure in mW, within the gain range; required.
- `PAC1921_SAMPLE_COUNT`: samples averaged, a power of two from 1 to 2048; required.

## API

| Call | Does |
| --- | --- |
| `pac_init()` | Identifies the chip, configures it and the READ/INT pin, and checks the configuration back; `NOTREADY` on a wrong identity or configuration. After a success it returns `OK` without bus access until a read's bus transfer fails. `pac_measurement_start()` calls it first. |
| `pac_measurement_start()` | Starts a free-run integration (READ/INT high); `NOTREADY` if one is running. |
| `pac_measurement_ready()` | True once the integration time has passed; no bus traffic. |
| `pac_measurement_read(&m)` | Consumes a ready acquisition into `pac_measurements_t` and starts the next; `NOTREADY` if not ready. |
| `pac_measurement_cancel()` | Drops the acquisition (READ/INT low). |
| `pac_read_avg_all(&m)` | Starts if idle, blocks until the integration ends, then reads like `pac_measurement_read()`. |
| `pac_measurement_read_selected(mask, &m)` | Like `pac_measurement_read()`, but fetches only the quantities in `mask` into `pac_selected_measurements_t`. |
| `pac_read_avg_selected(mask, &m)` | Like `pac_read_avg_all()`, for the quantities in `mask`. |
| `pac_read_avg_voltage_mV(&mv)`, `pac_read_avg_current_mA(&ma)`, `pac_read_avg_power_mW(&mw)`, `pac_read_avg_power_uW(&uw)` | Store one quantity in the `int32_t` argument: from the last `pac_measurement_read()` or `pac_read_avg_all()` result if it is under 50 ms old, else through `pac_read_avg_all()`. A selective read, a cancel or a failure discards that result. |
| `pac_last_overflow_get()`, `pac_last_gain_get()`, `pac_last_integration_get()`, `pac_last_control_get()`, `pac_last_revision_get()` | Return the last overflow flags and register values read, for diagnostics. |

## Use

- Gain ranges: full scale is `1e8 / (PAC1921_RSENSE_UOHM x 2^PAC1921_DI_GAIN_CODE)` mA for current, `32000 / 2^PAC1921_DV_GAIN_CODE` mV for voltage and `3.2e9 / (PAC1921_RSENSE_UOHM x 2^PAC1921_DI_GAIN_CODE x 2^PAC1921_DV_GAIN_CODE)` mW for power. The build stops unless each is a whole number, the design maxima fit, and the power full scale fits an `int32_t` in microwatts.
- The driver drives READ/INT as a push-pull output: high to integrate, low to freeze a snapshot.
- The driver fixes the post-filters (off) and the ADC resolution (11-bit).
- Call from one task: the driver takes no lock.
- Timing: an integration lasts the worst-case VPOWER period for `PAC1921_SAMPLE_COUNT` (0.93 ms at 1 sample to 1.03 s at 2048) plus 86 us. Every read first blocks for the 42 us result-latch settle. Both durations are rounded up to whole ticks, plus one tick. `configTICK_RATE_HZ` must divide 1000000.
- The request mask is `PAC1921_REQUEST_VOLTAGE`, `PAC1921_REQUEST_CURRENT`, `PAC1921_REQUEST_POWER` or `PAC1921_REQUEST_ALL` (or-ed); a zero or other mask returns `BADPARAM`. The result's `request_mask` records what it carries.
- Range faults are the `overflow` bits `PAC1921_VPOWER_OVERFLOW`, `PAC1921_VBUS_OVERFLOW` and `PAC1921_VSENSE_OVERFLOW`, fetched by every read.
  - Selective reads return `OK`: check `overflow` yourself.
  - `pac_measurement_read()` and `pac_read_avg_all()` fill the structure and return `FAULT` on any range fault.
  - The single-quantity reads return `FAULT` on their own channel's bit (power: any bit).
- Bus cost: a selective read starts with one transaction for the overflow byte, 3 bytes when it includes power. Voltage, current or both add one more transaction. Full reads (`pac_measurement_read()` and `pac_read_avg_all()`) move the whole 22-byte block.
