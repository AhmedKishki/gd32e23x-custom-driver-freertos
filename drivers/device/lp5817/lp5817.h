#pragma once

#include <stdint.h>

#include "FreeRTOS.h"
#include "product.h"

#ifndef LP5817_I2C_ADDRESS
#error "lp5817 requires LP5817_I2C_ADDRESS in product.h"
#endif

_Static_assert(LP5817_I2C_ADDRESS == 0x5AU,
               "LP5817_I2C_ADDRESS must be 0x5A, the LP5817's fixed address (7-bit 0x2D)");

/* LP5817 3-channel RGB LED driver (TI datasheet SNVSCQ2A, 2025-08).
 * Register and field names follow the datasheet. */

/* ---- Register map (Table 7-6) ---- */
#define LP5817_REG_CHIP_EN              0x00U
#define LP5817_REG_DEV_CONFIG2          0x03U
#define LP5817_REG_RESET_CMD            0x0EU
#define LP5817_REG_UPDATE_CMD           0x0FU
#define LP5817_REG_FLAG_CLR             0x13U
#define LP5817_REG_OUT0_DC              0x14U
#define LP5817_REG_OUT0_MANUAL_PWM      0x18U
#define LP5817_REG_FLAG                 0x40U

/* ---- Register fields (Tables 7-8 to 7-12) ---- */
#define LP5817_CHIP_EN                  0x01U
#define LP5817_OUT0_EN                  0x01U
#define LP5817_OUT1_EN                  0x02U
#define LP5817_OUT2_EN                  0x04U
#define LP5817_LED_FADE_TIME_SHIFT      4U
#define LP5817_OUT0_FADE_EN             0x01U
#define LP5817_OUT1_FADE_EN             0x02U
#define LP5817_OUT2_FADE_EN             0x04U
#define LP5817_OUT0_EXP_EN              0x10U
#define LP5817_OUT1_EXP_EN              0x20U
#define LP5817_OUT2_EXP_EN              0x40U

#define LP5817_RESET                    0xCCU
#define LP5817_UPDATE                   0x55U

/* The same bits in FLAG and FLAG_CLR: writing a 1 to FLAG_CLR clears it. */
#define LP5817_FLAG_POR                 0x01U
#define LP5817_FLAG_TSD                 0x02U

/* Field order is the wiring: red on OUT0, green on OUT1, blue on OUT2. */
typedef struct { uint8_t red; uint8_t green; uint8_t blue; } lp5817_rgb_t;

typedef struct {
    lp5817_rgb_t rgb;   /* DC at full brightness, from the application */
    uint16_t on_ms;     /* phase at full brightness */
    uint16_t off_ms;    /* phase dark; 0 means steady */
    uint16_t fade_ms;   /* each phase edge ramps over this; 0 = sharp edges */
} lp5817_animation_t;

/* lp5817_init() and lp5817_show() belong to one task; lp5817_read_flags()
 * keeps no state, so any task may call it. */

int lp5817_init(void);
int lp5817_read_flags(uint8_t *flags);
int lp5817_show(const lp5817_animation_t *animation, TickType_t *ticks_to_next);
