# pwm

PWM outputs on the channels of TIMER0, TIMER2 and TIMER13 to TIMER16 of the GD32E23x. Built on: none.

## product.h

- `CLOCK_SYSTEM_HZ`: from the clock section; the timers count at this clock, since `clock` runs every bus at it; required.

## API

| Call | Does |
| --- | --- |
| `pwm_init(&pwm)` | Sets the channel to PWM mode 0, active high, with the duty in `pwm.duty`, then enables the timer's clock, loads `prescaler` and `period`, restarting its counter, and runs it; on TIMER0 and TIMER14 to TIMER16 it also enables the primary output. `pwm.duty` is in effect when it returns, also on a channel that was running. Stores the frequency in `pwm.frequency_hz`. Returns the frequency in whole Hz, rounded down, or `FAULT` for a wrong setup. |
| `pwm_set_duty(&pwm, duty)` | Sets `duty` counts high per cycle, 0 to `period`, from the next cycle on. Returns `BADPARAM` above `period`. |
| `pwm_set_duty_percent(&pwm, percent)` | Sets the duty to `period * percent / 100` counts, rounded down, for `percent` 0 to 100. Returns `BADPARAM` above 100. |
| `pwm_set_low(&pwm)` | Sets duty 0: the output stays low. |
| `pwm_set_high(&pwm)` | Sets duty `period`: the output stays high. |

## Use

- An output is a `pwm_t`:
  - `timer`: `TIMER0`, `TIMER2`, `TIMER13`, `TIMER14`, `TIMER15` or `TIMER16`.
  - `channel`: `TIMER_CH_0` to `TIMER_CH_3` on TIMER0 and TIMER2, `TIMER_CH_0` or `TIMER_CH_1` on TIMER14, `TIMER_CH_0` on TIMER13, TIMER15 and TIMER16.
  - `prescaler`: 0 to 65535; the counter counts at `CLOCK_SYSTEM_HZ / (prescaler + 1)`.
  - `period`: 1 to 65535, the counts per PWM cycle; the counter counts 0 to `period - 1` and wraps.
  - The output runs at `CLOCK_SYSTEM_HZ / ((prescaler + 1) * period)`. At 72 MHz, `prescaler` 0 and `period` 3600 give 20 kHz.
  - `duty`: the starting duty, 0 to `period` counts; 0 if left out. `pwm_init()` puts it in effect, so the output never sees another duty first.
  - `duty` and `frequency_hz` are written by the calls, so the descriptor is not `const`. After `pwm_init()`, read them; do not write them.
- Use one `pwm_t` per channel, and change its duty only through the `pwm_*` calls: then `duty` always equals the channel's duty register.
- The channels of one timer share its counter: give every `pwm_t` on that timer the same `prescaler` and `period`. The driver does not check this, and the last `pwm_init()` sets the timer.
- Call `pwm_init()` once per output. It restarts the timer's counter, which cuts the current cycle of the timer's other outputs short once; their setup and duty stay.
- Duty 0 keeps the output low, and duty `period` keeps it high. A new duty takes effect at the start of the next cycle.
- A wrong setup returns `FAULT` and changes nothing: a null pointer, a timer not listed above, a channel the timer does not have, `period` 0 or `duty` above `period`. The application decides what happens next.
- `frequency_hz` is whole Hz rounded down; below 1 Hz it is 0.
- The driver touches no pin: set up the channel's pin in AF mode with `gpio_config()`. The GD32E230 datasheet's pin definitions list which pin and AF carry each channel.
- The driver takes no lock: drive each output from one task.
