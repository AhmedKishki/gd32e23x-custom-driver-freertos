# pwm

PWM outputs on the channels of TIMER2 and TIMER13 to TIMER16 of the GD32E23x. Built on: none.

## product.h

- `CLOCK_SYSTEM_HZ`: from the clock section; the timers count at this clock, since `clock` runs every bus at it; required.

## API

| Call | Does |
| --- | --- |
| `pwm_timer_init(&timer)` | Enables the timer's clock, resets the whole timer, loads `prescaler` and `period` and starts the counter. On TIMER14 to TIMER16 it also enables the primary output. Returns `OK`, or `FAULT` for a wrong setup. |
| `pwm_init(&pwm)` | Sets the channel to PWM mode 0, active high, with duty 0, and stores the frequency in `pwm.frequency_hz`. Returns the frequency in whole Hz, rounded down, or `FAULT` for a wrong setup. |
| `pwm_set_duty(&pwm, duty)` | Sets `duty` counts high per cycle, 0 to `period`, from the next cycle on. Returns `BADPARAM` above `period`. |
| `pwm_set_duty_percent(&pwm, percent)` | Sets the duty to `period * percent / 100` counts, rounded down, for `percent` 0 to 100. Returns `BADPARAM` above 100. |
| `pwm_set_low(&pwm)` | Sets duty 0: the output stays low. |
| `pwm_set_high(&pwm)` | Sets duty `period`: the output stays high. |

## Use

- A timer is a `pwm_timer_t`:
  - `timer`: `TIMER2`, `TIMER13`, `TIMER14`, `TIMER15` or `TIMER16`.
  - `prescaler`: 0 to 65535; the counter counts at `CLOCK_SYSTEM_HZ / (prescaler + 1)`.
  - `period`: 1 to 65535, the counts per PWM cycle; the counter counts 0 to `period - 1` and wraps.
  - Every channel of the timer runs at `CLOCK_SYSTEM_HZ / ((prescaler + 1) * period)`. At 72 MHz, `prescaler` 0 and `period` 3600 give 20 kHz.
  - The descriptor is only read, so it may be `const`.
- An output is a `pwm_t`:
  - `timer`: its `pwm_timer_t`.
  - `channel`: `TIMER_CH_0` to `TIMER_CH_3` on TIMER2, `TIMER_CH_0` or `TIMER_CH_1` on TIMER14, `TIMER_CH_0` on TIMER13, TIMER15 and TIMER16.
  - `duty` and `frequency_hz` are written by the calls, so the descriptor is not `const`. Read them; do not write them.
- Duty 0 keeps the output low, and duty `period` keeps it high. A new duty takes effect at the start of the next cycle.
- Call `pwm_timer_init()` once per timer, then `pwm_init()` once per output. `pwm_timer_init()` resets the whole timer: calling it again turns off every output of that timer until each one's `pwm_init()` runs again.
- A wrong setup returns `FAULT` and changes nothing: `pwm_timer_init()` for a null pointer, a timer not listed above or `period` 0; `pwm_init()` for a null pointer or a channel the timer does not have. The application decides what happens next.
- `frequency_hz` is whole Hz rounded down; below 1 Hz it is 0.
- The driver touches no pin: set up the channel's pin in AF mode with `gpio_config()`. The GD32E230 datasheet's pin definitions list which pin and AF carry each channel.
- The driver takes no lock: drive each output from one task.
