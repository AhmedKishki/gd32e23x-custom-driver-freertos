# adc

The GD32E23x ADC: one software-triggered 12-bit conversion of a single channel at a time. Built on: none.

## product.h

None.

## API

| Call | Does |
| --- | --- |
| `adc_init()` | Configures and calibrates the ADC and creates its mutex. Always returns `OK`. |
| `adc_read_channel_mV(channel)` | Converts `channel` and returns millivolts, against a fixed 3300 mV full scale. |
| `adc_read_channel_raw(channel)` | Converts `channel` and returns the 12-bit code. |

## Use

- Call `adc_init()` once before any read; reads return `NOTREADY` until then.
- A read returns its value (0 or more) or an error (negative): test the result with `< 0`, not `== OK`.
- Any task may read: a mutex serialises the conversions. A read busy-polls up to 2 ms plus one tick for the conversion, without yielding, and returns `ADC_ERR_EOC` on a timeout.
- The driver fixes the ADC clock (APB2/2), right-aligned 12-bit results and the sample times (7.5 cycles for the mV read, 1.5 for the raw read).
- The driver touches no pin: set up the pin of `channel` as an analog input with `gpio_config()`.
