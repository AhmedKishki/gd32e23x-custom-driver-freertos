#include "fxl6408.h"
#include "rc.h"

#include "i2c.h"

#if !defined(FXL6408_I2C_ADDRESS) || !defined(FXL6408_CFG_DIRECTION) \
    || !defined(FXL6408_CFG_HIGHZ)
#error "fxl6408 requires FXL6408_I2C_ADDRESS, FXL6408_CFG_DIRECTION and FXL6408_CFG_HIGHZ in product.h"
#endif

_Static_assert((FXL6408_I2C_ADDRESS & 1U) == 0U && FXL6408_I2C_ADDRESS <= 0xFEU,
               "FXL6408_I2C_ADDRESS must be an 8-bit I2C write address");
_Static_assert(FXL6408_CFG_DIRECTION <= 0xFFU && FXL6408_CFG_HIGHZ <= 0xFFU,
               "FXL6408_CFG_DIRECTION and FXL6408_CFG_HIGHZ must be register bytes");

static uint8_t last_output = 0xFFU;

int fxl6408_write_output(uint8_t output)
{
    int rc;

    if (output == last_output) {
        return OK;
    }

    rc = i2c_smbus_write_byte(FXL6408_I2C_ADDRESS,
                              FXL6408_REG_OUTSTATE,
                              &output);
    if (rc == OK) {
        last_output = output;
    }
    return rc;
}

int fxl6408_init(void)
{
    uint8_t direction = FXL6408_CFG_DIRECTION;
    uint8_t high_z = FXL6408_CFG_HIGHZ;
    int rc;

    rc = i2c_smbus_write_byte(FXL6408_I2C_ADDRESS,
                              FXL6408_REG_IODIR,
                              &direction);
    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_write_byte(FXL6408_I2C_ADDRESS,
                              FXL6408_REG_HIGHZ,
                              &high_z);
    if (rc != OK) {
        return rc;
    }

    last_output = 0xFFU;
    return fxl6408_write_output(FXL_LEFT_OFF | FXL_RIGHT_OFF);
}
