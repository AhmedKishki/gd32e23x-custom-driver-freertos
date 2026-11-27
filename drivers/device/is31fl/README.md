# is31fl

Lumissil IS31FL3237 36-output LED driver (datasheet Rev. G): per-output PWM and scaling plus a global current, staged in RAM and written over I2C. Built on: gpio, i2c.

## product.h

- `IS31FL_I2C_ADDRESS`: 8-bit I2C write address, even; required.
- `IS31FL_EN_GPIO_PORT`: port of the enable pin; required.
- `IS31FL_EN_GPIO_PIN`: enable pin, driven push-pull; required.
- `IS31FL_EN_ACTIVE_LEVEL`: level that enables the device, 1 high or 0 low; required.

## API

| Call | Does |
| --- | --- |
| `is31fl_init(global_current)` | Configures and asserts the enable pin, then resets the device: every output at full scaling and PWM 0, 8-bit PWM, the given global current, latched. |
| `is31fl_set_enabled(enabled)` | Drives the enable pin (SDB) only. |
| `is31fl_set_global_current(global_current)` | Writes the global current at once, skipping a value the device already holds. |
| `is31fl_stage_all_pwm(pwm)` | Stages one PWM value for every output. |
| `is31fl_stage_output_pwm(output, pwm)` | Stages the PWM of output `output` (1 to 36). |
| `is31fl_stage_all_scaling(scaling)` | Stages one scaling value for every output. |
| `is31fl_stage_output_scaling(output, scaling)` | Stages the scaling of output `output` (1 to 36). |
| `is31fl_update()` | Writes the staged PWM registers that changed, then UPDATE. |
| `is31fl_apply_scaling()` | Writes the staged scaling registers that changed. |
| `is31fl_refresh()` | Forgets what the device holds, so the next update, scaling write and global-current write rewrite every register. |

## Use

- Call from one context: the calls are not reentrant.
- Call `is31fl_init()` before any other call: it overwrites the staged values, and `is31fl_update()`, `is31fl_apply_scaling()` and `is31fl_set_global_current()` return `NOTREADY` until it succeeds.
- Staging calls do no I2C; an output outside 1 to 36 returns `BADPARAM`.
- `is31fl_update()` returns `NOTREADY` without bus access while the enable pin is low. The staged frame stays pending.
- `is31fl_apply_scaling()` works while the enable pin is low. Each scaling register takes effect when written.
- Output current is full-scale current x global current/256 x scaling/256 x PWM/256.
- `is31fl_set_enabled()` does no I2C, so it may be called inside a critical section. The device keeps its registers while the enable pin is low. A rising edge on the enable pin resets the device's I2C interface and can silently drop a write in progress: after enabling, call `is31fl_refresh()` so the next writes rewrite every register.
