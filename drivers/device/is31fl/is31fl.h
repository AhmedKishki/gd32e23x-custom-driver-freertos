#pragma once

#include <stdbool.h>
#include <stdint.h>

/* IS31FL3237 36-output LED driver (Lumissil datasheet Rev. G, 2024-10-08).
 * Register and field names follow the datasheet. */

/* ---- Register map (Table 2) ---- */
#define IS31FL_REG_CONTROL              0x00U
/* Two bytes per output: PWM_L at 01h, 03h, ... and PWM_H at 02h, 04h, ... */
#define IS31FL_REG_PWM_START            0x01U
#define IS31FL_REG_PWM_END              0x48U
#define IS31FL_REG_UPDATE               0x49U
/* One byte per output. */
#define IS31FL_REG_SCALING_START        0x4AU
#define IS31FL_REG_SCALING_END          0x6DU
#define IS31FL_REG_GLOBAL_CURRENT       0x6EU
#define IS31FL_REG_RESET                0x7FU

#define IS31FL_OUTPUT_COUNT             36U

/* ---- 00h Control Register (Table 3) ---- */
#define IS31FL_CONTROL_SSD              0x01U   /* 1 = normal operation */
#define IS31FL_CONTROL_PMS_8BIT         0x00U   /* D2:D1, PWM resolution */
#define IS31FL_CONTROL_OSC_16MHZ        0x00U   /* D6:D4, oscillator */
/* 8-bit PWM on the 16 MHz oscillator gives 62 kHz (Table 4), above the
 * audible range the datasheet recommends avoiding. */
#define IS31FL_CONTROL_NORMAL_8BIT      \
    (IS31FL_CONTROL_OSC_16MHZ | IS31FL_CONTROL_PMS_8BIT | IS31FL_CONTROL_SSD)

/* ---- 4Ah~6Dh LED Scaling (Table 7) and 6Eh Global Current (Table 8) ---- */
#define IS31FL_SCALING_FULL             0xFFU
#define IS31FL_SCALING_OFF              0x00U
#define IS31FL_GLOBAL_CURRENT_FULL      0xFFU
#define IS31FL_GLOBAL_CURRENT_HALF      \
    (IS31FL_GLOBAL_CURRENT_FULL / 2U)
#define IS31FL_GLOBAL_CURRENT_OFF       0x00U


/* These calls are deliberately non-reentrant: exactly one context may own the
 * device, and other contexts must hand requests to that owner. */

/* Configures the product-selected enable (SDB) GPIO, asserts it, then resets
 * and configures the device: every output at full scaling, PWM zero, the given
 * global current, 8-bit PWM in normal operation, latched. The pin's port and
 * active level come from product.h. */
int is31fl_init(uint8_t global_current);

/* Drives SDB only. It performs no I2C access, so it may be called inside a
 * critical section. The device keeps its registers while SDB is low. */
void is31fl_set_enabled(bool enabled);

/* Takes effect immediately. A value the device already holds is not
 * rewritten. Returns NOTREADY before a successful is31fl_init(). */
int is31fl_set_global_current(uint8_t global_current);

/* Staging only touches RAM and costs no I2C. Outputs are numbered OUT1..OUT36
 * as in the datasheet; an output outside that range returns BADPARAM. */
int is31fl_stage_all_pwm(uint8_t pwm);
int is31fl_stage_output_pwm(uint8_t output, uint8_t pwm);
int is31fl_stage_all_scaling(uint8_t scaling);
int is31fl_stage_output_scaling(uint8_t output, uint8_t scaling);

/* Writes only the PWM registers whose staged value differs from the device,
 * then latches them with UPDATE (49h). The device ignores UPDATE while SDB is
 * low, so this returns NOTREADY without bus access while disabled (or before
 * a successful is31fl_init()) and keeps the staged frame pending. */
int is31fl_update(void);

/* Drops the record of what the device holds, so the next is31fl_update(),
 * is31fl_apply_scaling() and is31fl_set_global_current() rewrite every
 * register instead of only the changed ones. The device keeps its registers
 * through hardware shutdown, but an SDB rising edge resets its I2C interface,
 * so a write that lands on one can be lost silently. Call this before
 * redrawing anything that must not stay wrong. */
void is31fl_refresh(void);

/* Writes only the scaling registers whose staged value differs from the
 * device. Output current is I_MAX * global_current/256 * scaling/256 *
 * pwm/256, so scaling trims or masks off individual outputs independently of
 * the staged PWM frame. Each register takes effect as it is written and needs
 * no UPDATE, and the device accepts the writes while SDB is low, so this
 * returns NOTREADY only before a successful is31fl_init(). */
int is31fl_apply_scaling(void);
