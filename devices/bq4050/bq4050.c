#include "bq4050.h"
#include "rc.h"

#include "FreeRTOS.h"
#include "task.h"
#include "i2c.h"

#ifndef BQ4050_I2C_ADDRESS
#error "bq4050 requires BQ4050_I2C_ADDRESS in product.h"
#endif

_Static_assert((BQ4050_I2C_ADDRESS & 1U) == 0U && BQ4050_I2C_ADDRESS <= 0xFEU,
               "BQ4050_I2C_ADDRESS must be an 8-bit I2C write address");

int bq_sbs_read_byte(uint8_t cmd, uint8_t *out)
{
    int rc;
    rc = i2c_smbus_read_byte(BQ4050_I2C_ADDRESS, cmd, out);
    return rc;
}

int bq_sbs_read_word(uint8_t cmd, uint8_t *out) {
    int rc;
    rc = i2c_smbus_read_word(BQ4050_I2C_ADDRESS, cmd, out);
    return rc;
}

int bq_sbs_read_block(uint8_t cmd, uint8_t *out, uint8_t len) {
    int rc;
    rc = i2c_smbus_read_block(BQ4050_I2C_ADDRESS, cmd, out, len);
    return rc;
}

int bq_mac_cmd(uint16_t cmd) {
    int rc;
    rc = bq_mac_write(cmd, NULL, 0);
    return rc;
}

int bq_mac_read(uint16_t cmd, uint8_t *out, uint8_t len) {
    if (len > 32u) {
        return BADPARAM;
    }
    if ((len > 0u) && (out == NULL)) {
        return BADPARAM;
    }

    uint8_t temp[2u + len];

    uint8_t cmd_le[2];
    cmd_le[0] = (uint8_t)(cmd & 0xFFu);
    cmd_le[1] = (uint8_t)((cmd >> 8) & 0xFFu);

    int rc = i2c_smbus_write_block(BQ4050_I2C_ADDRESS, BQ4050_MAC_ADDRESS, cmd_le, 2u);
    if (rc != OK) {
        return rc;
    }
    rc = i2c_smbus_read_block(BQ4050_I2C_ADDRESS, BQ4050_MAC_ADDRESS, temp, 2u + len);
    if (rc != OK) {
        return rc;
    }

    if (temp[0] != cmd_le[0]) {
        return FAULT;
    }
    if (temp[1] != cmd_le[1]) {
        return FAULT;
    }

    for (uint8_t i = 0; i < len; i++) {
        out[i] = temp[2u + i];
    }

    return OK;
}

int bq_mac_write(uint16_t cmd, const uint8_t *data, uint8_t len) {
    if (len > 32u) {
        return BADPARAM;
    }
    if ((len > 0u) && (data == NULL)) {
        return BADPARAM;
    }

    uint8_t temp[2 + len];
    temp[0] = (uint8_t)(cmd & 0xFFu);
    temp[1] = (uint8_t)((cmd >> 8) & 0xFFu);

    for (uint8_t i = 0; i < len; i++) {
        temp[2u + i] = data[i];
    }

    return i2c_smbus_write_block(BQ4050_I2C_ADDRESS, BQ4050_MAC_ADDRESS, temp, 2u + len);
}

/* SMBus words arrive low byte first; combine into host order. */
int bq_read_u16(uint8_t cmd, uint16_t *out)
{
    uint8_t raw[2];
    int rc = bq_sbs_read_word(cmd, raw);
    if (rc == OK) {
        *out = (uint16_t)raw[0] | ((uint16_t)raw[1] << 8);
    }
    return rc;
}

int bq_calibrate_stop()
{
    int rc;
    uint8_t status[2];

    // Check Calibration Status: ManufacturingStatus() via MAC
    // (SBS 0x57 is block protocol, so a plain word read would misalign
    // against the leading count byte)
    rc = bq_mac_read(BQ4050_MAC_MANUFACTURING_STATUS, status, 2);
    if (rc < 0) {
        return rc;
    }
    if ((status[1] & 0x80) != 0) {  // CAL_EN, bit 15
        // Disable Calibration
        rc = bq_mac_cmd(BQ4050_MAC_CALIBRATION_MODE);
        if (rc < 0) {
            return rc;
        }
    }

    return OK;
}

int bq_calibrate_start()
{
    int rc;
    uint8_t status[2];

    // Check Calibration Status: ManufacturingStatus() via MAC
    rc = bq_mac_read(BQ4050_MAC_MANUFACTURING_STATUS, status, 2);
    if (rc < 0) {
        return rc;
    }
    if ((status[1] & 0x80) == 0) {  // CAL_EN, bit 15
        // Enable Calibration
        rc = bq_mac_cmd(BQ4050_MAC_CALIBRATION_MODE);
        if (rc < 0) {
            return rc;
        }
    }

    return OK;
}
