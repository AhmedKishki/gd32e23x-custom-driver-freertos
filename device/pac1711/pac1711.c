#include <stddef.h>

#include "pac1711.h"
#include "i2c.h"
#include "FreeRTOS.h"
#include "task.h"

#define PAC1711_REG_CONTROL             0x01U
#define PAC1711_REG_AVERAGES            0x06U
#define PAC1711_REG_SMBUS_SETTINGS      0x12U
#define PAC1711_REG_NEG_PWR_FSR         0x13U
#define PAC1711_REFRESH                 0x00U
#define PAC1711_REFRESH_V               0x15U
#define PAC1711_SLEEP_CONTROL           0xE520U
#define PAC1711_AWAKE_AVERAGE_CONTROL   0x9520U
#define PAC1711_BYTE_COUNT              0x04U
#define PAC1711_AUTO_REFRESH            0x0003U

static bool pac1711_address_valid(uint8_t address)
{
    return (address >= 0x10U) && (address <= 0xEEU) &&
           ((address & 1U) == 0U);
}

static void pac1711_delay_ms(uint32_t minimum_ms)
{
    /* Round upward and add a tick: vTaskDelay can begin just before a tick. */
    const uint64_t ticks =
        ((uint64_t)minimum_ms * configTICK_RATE_HZ + 999ULL) / 1000ULL;

    vTaskDelay((TickType_t)(ticks + 1ULL));
}

static int pac1711_control_write(uint8_t address, uint16_t control)
{
    const uint8_t data[2] = {
        (uint8_t)(control >> 8), (uint8_t)control
    };

    return i2c_write_contiguous(address, PAC1711_REG_CONTROL, data, 2U);
}

int pac1711_refresh(uint8_t address, bool reset_accumulator)
{
    if (!pac1711_address_valid(address)) {
        return BADPARAM;
    }

    const uint8_t command = reset_accumulator ? PAC1711_REFRESH
                                             : PAC1711_REFRESH_V;

    /* Send Byte has no payload. Contiguous writes reject zero-length data. */
    return i2c_write_burst(address, &command, 1U);
}

int pac1711_init(uint8_t address)
{
    uint8_t settings;
    uint8_t control[2];
    const uint8_t unipolar = 0U;
    int rc;

    if (!pac1711_address_valid(address)) {
        return BADPARAM;
    }

    pac1711_delay_ms(20U); /* Datasheet maximum time to first communication. */
    rc = i2c_read_contiguous(address, PAC1711_REG_SMBUS_SETTINGS,
                             &settings, 1U);
    if (rc != OK) {
        return rc;
    }
    /* Do not reinterpret a byte-count-prefixed block as measurement data. */
    if ((settings & PAC1711_BYTE_COUNT) != 0U) {
        return NOTREADY;
    }
    rc = i2c_read_contiguous(address, PAC1711_REG_CONTROL, control, 2U);
    if (rc != OK) {
        return rc;
    }
    if ((control[1] & PAC1711_AUTO_REFRESH) != 0U) {
        return NOTREADY;
    }

    rc = pac1711_control_write(address, PAC1711_SLEEP_CONTROL);
    if (rc != OK) {
        return rc;
    }
    rc = pac1711_refresh(address, true);
    if (rc != OK) {
        return rc;
    }
    /* Finish any preceding continuous cycle, even at the slowest 8 sps. */
    pac1711_delay_ms(125U);

    rc = i2c_write_contiguous(address, PAC1711_REG_NEG_PWR_FSR,
                              &unipolar, 1U);
    if (rc != OK) {
        return rc;
    }
    rc = pac1711_control_write(address, PAC1711_AWAKE_AVERAGE_CONTROL);
    if (rc != OK) {
        return rc;
    }
    /* Section 4.9.1 requires REFRESH, not REFRESH_V, on mode entry. */
    return pac1711_refresh(address, true);
}

int pac1711_read(uint8_t address, pac1711_measurements_t *out)
{
    uint8_t data[8];
    pac1711_measurements_t measurement;
    int rc;

    if (!pac1711_address_valid(address) || out == NULL) {
        return BADPARAM;
    }

    /* Variable-width registers 06h, 07h, 08h: 2 + 2 + 4 bytes, MSB first. */
    rc = i2c_read_contiguous(address, PAC1711_REG_AVERAGES, data, 8U);
    if (rc != OK) {
        return rc;
    }
    measurement.voltage_average_raw =
        (uint16_t)(((uint16_t)data[0] << 4) | (data[1] >> 4));
    measurement.sense_average_raw =
        (uint16_t)(((uint16_t)data[2] << 4) | (data[3] >> 4));
    measurement.power_raw = ((uint32_t)data[4] << 16) |
                            ((uint32_t)data[5] << 8) | data[6];
    *out = measurement;
    return OK;
}

int pac1711_configuration_check(uint8_t address, bool acknowledge_reset)
{
    uint8_t identity[2];
    uint8_t active[3];
    uint8_t presets[4];
    uint8_t settings;
    int rc;

    if (!pac1711_address_valid(address)) {
        return BADPARAM;
    }
    rc = i2c_read_contiguous(address, 0xFDU, identity, 2U);
    if (rc != OK) {
        return rc;
    }
    if (identity[0] != 0x80U || identity[1] != 0x54U) {
        return NOTREADY;
    }
    rc = i2c_read_contiguous(address, 0x17U, active, 3U);
    if (rc != OK) {
        return rc;
    }
    if (active[0] != 0x95U || active[1] != 0x20U || active[2] != 0U) {
        return NOTREADY;
    }
    rc = i2c_read_contiguous(address, 0x25U, presets, 4U);
    if (rc != OK) {
        return rc;
    }
    if (presets[0] != 0U || presets[1] != 0U ||
        presets[2] != 0U || presets[3] != 0U) {
        return NOTREADY;
    }
    rc = i2c_read_contiguous(address, PAC1711_REG_SMBUS_SETTINGS,
                             &settings, 1U);
    if (rc != OK) {
        return rc;
    }
    if ((settings & PAC1711_BYTE_COUNT) != 0U ||
        (!acknowledge_reset && (settings & 0x10U) != 0U)) {
        return NOTREADY;
    }
    if (acknowledge_reset) {
        settings &= (uint8_t)~0x10U;
        return i2c_write_contiguous(address, PAC1711_REG_SMBUS_SETTINGS,
                                    &settings, 1U);
    }
    return OK;
}

int pac1711_snapshot_read(uint8_t address, pac1711_snapshot_t *out)
{
    uint8_t data[19];
    uint8_t maxima[6];
    pac1711_snapshot_t snapshot = {0};
    int rc;

    if (!pac1711_address_valid(address) || out == NULL) {
        return BADPARAM;
    }
    /* 02h..07h: count(4), accumulator(7), latest inputs(2+2), averages(2+2). */
    rc = i2c_read_contiguous(address, 0x02U, data, 19U);
    if (rc != OK) {
        return rc;
    }
    rc = i2c_read_contiguous(address, 0x0AU, maxima, 6U);
    if (rc != OK) {
        return rc;
    }
    snapshot.sample_count = ((uint32_t)data[0] << 24) |
                            ((uint32_t)data[1] << 16) |
                            ((uint32_t)data[2] << 8) | data[3];
    for (uint8_t i = 4U; i < 11U; i++) {
        snapshot.power_sum_raw = (snapshot.power_sum_raw << 8) | data[i];
    }
    snapshot.voltage_average_raw =
        (uint16_t)(((uint16_t)data[15] << 4) | (data[16] >> 4));
    snapshot.sense_average_raw =
        (uint16_t)(((uint16_t)data[17] << 4) | (data[18] >> 4));
    snapshot.voltage_max_raw =
        (uint16_t)(((uint16_t)maxima[0] << 4) | (maxima[1] >> 4));
    snapshot.sense_max_raw =
        (uint16_t)(((uint16_t)maxima[4] << 4) | (maxima[5] >> 4));
    *out = snapshot;
    return OK;
}
