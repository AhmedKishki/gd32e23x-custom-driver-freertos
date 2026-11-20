#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "rc.h"

typedef struct {
    uint16_t voltage_average_raw; /* 12-bit unsigned, 42 V full scale. */
    uint16_t sense_average_raw;   /* 12-bit unsigned, 100 mV full scale. */
    uint32_t power_raw;           /* 24-bit unsigned, latest VBUS * VSENSE. */
} pac1711_measurements_t;

typedef struct {
    uint32_t sample_count;
    uint64_t power_sum_raw;
    uint16_t voltage_average_raw;
    uint16_t sense_average_raw;
    uint16_t voltage_max_raw;
    uint16_t sense_max_raw;
} pac1711_snapshot_t;

/* Standalone, task-context driver. The caller owns I2C initialisation and
 * serialises the complete trigger/wait/read sequence for each device.
 * Addresses use the I2C driver's 8-bit write-address format, not 7-bit form.
 * No product address, shunt resistance, GPIO or physical scaling is assumed.
 *
 * init waits for power-up and enters Sleep before selecting Single-shot Awake
 * Average mode (8 samples), unipolar ranges and manual refresh. It issues the
 * mandatory first REFRESH, starting an acquisition, but does not wait for it.
 * It expects reset/default BYTE_COUNT=0 and AUTO_REFRESH=0 settings.
 * Reinitialise after a device reset or an uncertain transaction failure.
 */
int pac1711_init(uint8_t address);

/* Refresh snapshots the preceding acquisition and triggers the next one.
 * reset_accumulator selects REFRESH (true) or REFRESH_V (false).
 * Wait for the preceding acquisition to finish before issuing another trigger,
 * and for refresh data transfer to complete before reading the snapshot.
 * This API neither detects completion nor imposes a measurement delay; the
 * caller must honour datasheet section 4.9 timing, including initial wake-up.
 */
int pac1711_refresh(uint8_t address, bool reset_accumulator);

/* Read the existing snapshot, without refreshing or triggering a conversion.
 * Voltage/current are eight-sample averages; power is NOT averaged power.
 * OK means the bus transfer succeeded, not that a fresh conversion completed.
 * The output remains unchanged on failure. */
int pac1711_read(uint8_t address, pac1711_measurements_t *out);

/* Read a frozen accumulator/average snapshot and maximum input codes.
 * No command is issued. The caller owns completion and refresh ordering. */
int pac1711_snapshot_read(uint8_t address, pac1711_snapshot_t *out);

/* Verify identity, active eight-sample unipolar configuration and zero presets.
 * acknowledge_reset clears POR after successful initialisation; otherwise a
 * detected reset returns NOTREADY. No conversion is triggered. */
int pac1711_configuration_check(uint8_t address, bool acknowledge_reset);
