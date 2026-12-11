# pac1711

Microchip PAC1711 power monitor over I2C: the average power of one Single-shot Awake Average measurement, in mW (datasheet DS20007058A). Built on: i2c.

## product.h

- `PAC1711_I2C_ADDRESS`: 8-bit I2C write address, even, 0x80 to 0x9E as pins A0 and A1 select (datasheet Table 5-1); required.
- `PAC1711_SAMPLE_COUNT`: samples per measurement, 4, 8, 16, 32, 64 or 128; required.
- `PAC1711_RSHUNT_UOHM`: shunt resistance in µΩ, for example 10000 for 10 mΩ; required.

## API

| Call | Does |
| --- | --- |
| `pac1711_init()` | Waits at least 20 ms for power-up, enters the Sleep state, selects Single-shot Awake Average mode with `PAC1711_SAMPLE_COUNT` samples, and waits for its first measurement. |
| `pac1711_measure_power_mw()` | Starts one measurement, waits at least `PAC1711_SAMPLE_COUNT` ms + 5 ms, and returns the average power in mW; `NOTREADY` if no sample was summed. |

## Use

- Call both from one task, after `i2c_init()`. Both block: a measurement for one wait, init for the power-up wait plus two measurement waits.
- A negative return is an error code from `rc.h`; zero or more is the power in mW.
- The wait counts 1 ms per sample (datasheet §1.2) plus a 5 ms guard. Over I2C the PAC1711 reports no completion, so the driver relies on this wait.
- The ranges are unipolar: 0 to 42 V on the bus, 0 to 100 mV across the shunt. Full-scale power is 42 V × 100 mV / RSHUNT (datasheet Eq. 4-5): 420 W at 10 mΩ.
