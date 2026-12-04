#pragma once

#include <stdint.h>

#include "product.h"

/* FXL6408 register-level I2C driver. Both RGB LEDs are active low and share
 * the OUTSTATE register. */
#define FXL6408_REG_IODIR    0x03U
#define FXL6408_REG_OUTSTATE 0x05U
#define FXL6408_REG_HIGHZ    0x07U
/* Address and reset configuration are selected in product.h. */

#define FXL_LEFT_RED       0x06U
#define FXL_LEFT_GREEN     0x05U
#define FXL_LEFT_BLUE      0x03U
#define FXL_LEFT_YELLOW    0x04U
#define FXL_LEFT_CYAN      0x01U
#define FXL_LEFT_MAGENTA   0x02U
#define FXL_LEFT_WHITE     0x00U
#define FXL_LEFT_OFF       0x07U

#define FXL_RIGHT_RED      0x30U
#define FXL_RIGHT_GREEN    0x28U
#define FXL_RIGHT_BLUE     0x18U
#define FXL_RIGHT_YELLOW   0x20U
#define FXL_RIGHT_CYAN     0x08U
#define FXL_RIGHT_MAGENTA  0x10U
#define FXL_RIGHT_WHITE    0x00U
#define FXL_RIGHT_OFF      0x38U

int fxl6408_init(void);
int fxl6408_write_output(uint8_t output);
