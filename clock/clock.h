#pragma once
#include "product.h"

/*
 * product.h selects the system clock with a single macro:
 *
 *     #define CLOCK_SYSTEM_HZ  72000000UL
 *
 * The oscillator, PLL source and multiplier, bus prescalers, flash latency and
 * startup timeouts are all derived from that value inside clock.c. 72 MHz is
 * currently the only supported value; clock.c fails to compile with a clear
 * message for anything else.
 */

void clock_init(void);
