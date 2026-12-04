#pragma once

/* =============================================================================
 * rc.h - shared return codes for the custom driver library
 * (custom_driver/).
 *
 * These are library-level constants and do NOT change per project. Board and
 * product specific settings live in the global product.h.
 * =============================================================================
 */

/* rc ≥ 0 is success, and rc < 0 is an error. */

/* ---- Generic status codes ---- */
#define OK          (0)
#define BADPARAM    (-1)
#define NOTREADY    (-2)
#define TIMEOUT     (-3)
#define BUSY        (-4)
#define FAULT       (-5)

/* ---- ADC driver errors ---- */
#define ADC_ERR_EOC (-6)

/* ---- I2C driver errors ---- */
#define I2C_ERR_MUTEX    (-10)
#define I2C_ERR_BUS      (-11)
#define I2C_ERR_ARBLOST  (-12)
#define I2C_ERR_OVERRUN  (-13)
#define I2C_ERR_PEC      (-14)
#define I2C_ERR_ACK      (-15)
#define I2C_ERR_NACK     (-16)
#define I2C_ERR_GENERIC  (-17)
#define I2C_ERR_RECOVERY (-18)
#define I2C_ERR_PROTOCOL (-19)



