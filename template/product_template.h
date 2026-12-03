/* Copy this file as product.h onto the include path and uncomment what your drivers need. */
#pragma once

#include "gd32e23x_adc.h"
#include "gd32e23x_dma.h"
#include "gd32e23x_fmc.h"
#include "gd32e23x_gpio.h"
#include "gd32e23x_i2c.h"
#include "gd32e23x_misc.h"
#include "gd32e23x_rcu.h"
#include "gd32e23x_syscfg.h"
#include "gd32e23x_usart.h"

/* ---- clock ---- */
// #define CLOCK_SYSTEM_HZ                 72000000UL   /* system clock in Hz; required; the only value implemented */

/* ---- exti ---- */
/* The driver owns EXTI lines 0 to 15 and their three interrupt vectors. */
// #define EXTI_IRQ_PRIORITY               0U           /* EXTI interrupt priority, 0U to 3U, at or below the kernel's syscall limit; required */

/* ---- flash ---- */
// #define FLASH_PAGE_SIZE                 0x00U        /* flash page size in bytes; required */

/* ---- i2c ---- */
// #define I2C_GPIO_PORT                   GPIOx        /* port of both bus pins; required */
// #define I2C_SCL_PIN                     GPIO_PIN_x   /* SCL pin, differs from I2C_SDA_PIN; required */
// #define I2C_SDA_PIN                     GPIO_PIN_x   /* SDA pin; required */
// #define I2C_SCL_AF                      GPIO_AF_x    /* SCL alternate function; required */
// #define I2C_SDA_AF                      GPIO_AF_x    /* SDA alternate function; required */
// #define I2C_SPEED_HZ                    100000U      /* bus rate in Hz, 10000U to 400000U; optional, default 100000U */

/* ---- lin ---- */
/* The driver owns USART0 and DMA channels 3 and 4. */
// #define LIN_COMMANDER                                /* node mode; define exactly one of LIN_COMMANDER and LIN_RESPONDER */
// #define LIN_RESPONDER                                /* node mode; see LIN_COMMANDER */
// #define LIN_GPIO_PORT                   GPIOx        /* port of both bus pins; required */
// #define LIN_TX_PIN                      GPIO_PIN_x   /* TX pin, differs from LIN_RX_PIN; required */
// #define LIN_RX_PIN                      GPIO_PIN_x   /* RX pin; required */
// #define LIN_TX_AF                       GPIO_AF_x    /* TX alternate function; required */
// #define LIN_RX_AF                       GPIO_AF_x    /* RX alternate function; required */
// #define LIN_USART_IRQ_PRIORITY          0U           /* USART interrupt priority, 0U to 3U; required */
// #define LIN_DMA_IRQ_PRIORITY            0U           /* DMA interrupt priority, 0U to 3U; required */

/* ---- uart ---- */
// #define UART_PERIPH                     USARTx       /* USART0 or USART1; required */
// #define UART_RCU                        RCU_USARTx   /* clock of that USART; required */
// #define UART_GPIO_PORT                  GPIOx        /* port of both pins; required */
// #define UART_TX_PIN                     GPIO_PIN_x   /* TX pin, differs from UART_RX_PIN; required */
// #define UART_RX_PIN                     GPIO_PIN_x   /* RX pin; required */
// #define UART_TX_AF                      GPIO_AF_x    /* TX alternate function; required */
// #define UART_RX_AF                      GPIO_AF_x    /* RX alternate function; required */

/* ---- bq4050 ---- */
// #define BQ4050_I2C_ADDRESS              0x00U        /* 8-bit I2C write address, even; required */

/* ---- fxl6408 ---- */
// #define FXL6408_I2C_ADDRESS             0x00U        /* 8-bit I2C write address, even; required */
// #define FXL6408_CFG_DIRECTION           0x00U        /* IODIR register byte, a set bit makes the pin an output; required */
// #define FXL6408_CFG_HIGHZ               0x00U        /* HIGHZ register byte, a set bit makes the output high-impedance; required */

/* ---- is31fl ---- */
// #define IS31FL_I2C_ADDRESS              0x00U        /* 8-bit I2C write address, even; required */
// #define IS31FL_EN_GPIO_PORT             GPIOx        /* port of the enable pin; required */
// #define IS31FL_EN_GPIO_PIN              GPIO_PIN_x   /* enable pin, driven push-pull; required */
// #define IS31FL_EN_ACTIVE_LEVEL          0U           /* level that enables the device, 1U high or 0U low; required */

/* ---- lp5817 ---- */
// #define LP5817_I2C_ADDRESS              0x5AU        /* 8-bit I2C write address; required, fixed by the chip */

/* ---- pac1921 ---- */
// #define PAC1921_I2C_ADDRESS             0x00U        /* 8-bit I2C write address, even; required */
// #define PAC1921_READ_INT_GPIO_PORT      GPIOx        /* port of the READ/INT pin; required */
// #define PAC1921_READ_INT_GPIO_PIN       GPIO_PIN_x   /* READ/INT pin; required */
// #define PAC1921_DI_GAIN_CODE            0U           /* current gain code, 0U to 7U; required */
// #define PAC1921_DV_GAIN_CODE            0U           /* voltage gain code, 0U to 5U; required */
// #define PAC1921_RSENSE_UOHM             0U           /* shunt resistance in micro-ohms, nonzero; required */
// #define PAC1921_DESIGN_MAX_CURRENT_MA   0U           /* largest current to measure in mA, within the gain range; required */
// #define PAC1921_DESIGN_MAX_POWER_MW     0U           /* largest power to measure in mW, within the gain range; required */
// #define PAC1921_SAMPLE_COUNT            0U           /* samples averaged, a power of two from 1U to 2048U; required */

/* ---- tps25751d ---- */
// #define TPS_I2C_ADDRESS                 0x00U        /* 8-bit I2C write address, even; required */
// #define TPS_PATCH_I2C_ADDRESS_7BIT      0x00U        /* 7-bit I2C address the patch is written to, up to 0x7FU; required */
