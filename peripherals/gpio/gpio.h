#pragma once
#include <stdbool.h>
#include "product.h"


typedef struct {
    uint32_t port;
    uint32_t pin;
    uint32_t mode;
    uint32_t pupd;
    uint32_t otype;
    uint32_t speed;
    int32_t af;
} gpio_t;


/* Individual configuration steps are exposed for peripherals whose required
 * register-write order differs from gpio_config().  They keep all GPIO
 * register access behind this driver. */
int gpio_enable_clock(const gpio_t *gpio);
void gpio_configure_mode(const gpio_t *gpio);
void gpio_configure_mode_as(const gpio_t *gpio, uint32_t mode,
                            uint32_t pupd);
void gpio_configure_output(const gpio_t *gpio);
void gpio_configure_af(const gpio_t *gpio);

/* Configure a pin completely: enable its port clock, set its mode, then set
 * output characteristics and alternate function when applicable. */
int gpio_config(const gpio_t *gpio);
void gpio_set(const gpio_t *gpio);
void gpio_reset(const gpio_t *gpio);
void gpio_toggle(const gpio_t *gpio);
bool gpio_read(const gpio_t *gpio);

/*
 * Drive an output pin to a logical level, choosing set or reset from the board's
 * wiring instead of repeating the choice at every call site.
 *
 * `level` is the logical state the caller wants: 1U for the state the pin calls
 * "on" and 0U for the other one. `polarity` states which electrical level
 * actually causes that state:
 *
 *   1U  high drives the pin on   (active-high, the usual wiring)
 *   0U  high drives the pin off  (active-low, the wiring is reversed)
 *
 * With both arguments compile-time constants, the branch folds away and
 * exactly one gpio_set() or gpio_reset() survives.
 *
 * Use this for any output whose active level product.h states as a polarity,
 * so the reversal lives in one place.
 */
#define GPIO_APPLY(pin, level, polarity)                                  \
    do {                                                                  \
        if (((level) != 0U) == ((polarity) != 0U)) {                      \
            gpio_set((pin));                                              \
        } else {                                                          \
            gpio_reset((pin));                                            \
        }                                                                 \
    } while (0)
