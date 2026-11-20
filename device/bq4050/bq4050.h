#pragma once

#include <stdint.h>

#include "product.h"

#define BQ4050_MAC_ADDRESS 0x44

/* BQ4050_I2C_ADDRESS is selected in product.h. */

// Regular SBS Command Register Addresses (Standard Smart Battery System commands)
#define BQ4050_CMD_REMAINING_CAPACITY_ALARM     0x01
#define BQ4050_CMD_REMAINING_TIME_ALARM         0x02
#define BQ4050_CMD_BATTERY_MODE                 0x03
#define BQ4050_CMD_TEMPERATURE                  0x08
#define BQ4050_CMD_VOLTAGE                      0x09
#define BQ4050_CMD_CURRENT                      0x0A
#define BQ4050_CMD_AVERAGE_CURRENT              0x0B
#define BQ4050_CMD_RELATIVE_STATE_OF_CHARGE     0x0D
#define BQ4050_CMD_ABSOLUTE_STATE_OF_CHARGE     0x0E
#define BQ4050_CMD_REMAINING_CAPACITY           0x0F
#define BQ4050_CMD_FULL_CHARGE_CAPACITY         0x10
#define BQ4050_CMD_RUN_TIME_TO_EMPTY            0x11
#define BQ4050_CMD_AVERAGE_TIME_TO_EMPTY        0x12
#define BQ4050_CMD_AVERAGE_TIME_TO_FULL         0x13
#define BQ4050_CMD_CHARGING_CURRENT             0x14
#define BQ4050_CMD_CHARGING_VOLTAGE             0x15
#define BQ4050_CMD_BATTERY_STATUS               0x16
#define BQ4050_CMD_CYCLE_COUNT                  0x17
#define BQ4050_CMD_DESIGN_CAPACITY              0x18
#define BQ4050_CMD_DESIGN_VOLTAGE               0x19
#define BQ4050_CMD_MANUFACTURER_DATE            0x1B
#define BQ4050_CMD_SERIAL_NUMBER                0x1C
#define BQ4050_CMD_MANUFACTURER_NAME            0x20
#define BQ4050_CMD_DEVICE_NAME                  0x21
#define BQ4050_CMD_DEVICE_CHEMISTRY             0x22
#define BQ4050_CMD_MANUFACTURER_DATA            0x23
#define BQ4050_CMD_CELL_VOLTAGE_4               0x3C
#define BQ4050_CMD_CELL_VOLTAGE_3               0x3D
#define BQ4050_CMD_CELL_VOLTAGE_2               0x3E
#define BQ4050_CMD_CELL_VOLTAGE_1               0x3F
#define BQ4050_CMD_SAFETY_ALERT                 0x50
#define BQ4050_CMD_SAFETY_STATUS                0x51
#define BQ4050_CMD_PF_ALERT                     0x52
#define BQ4050_CMD_PF_STATUS                    0x53
#define BQ4050_CMD_OPERATION_STATUS             0x54
#define BQ4050_CMD_CHARGING_STATUS              0x55
#define BQ4050_CMD_GAUGING_STATUS               0x56
#define BQ4050_CMD_MANUFACTURING_STATUS         0x57
#define BQ4050_CMD_AFE_REGISTER                 0x58
#define BQ4050_CMD_LIFETIME_DATA_BLOCK_1        0x60
#define BQ4050_CMD_LIFETIME_DATA_BLOCK_2        0x61
#define BQ4050_CMD_LIFETIME_DATA_BLOCK_3        0x62
#define BQ4050_CMD_LIFETIME_DATA_BLOCK_4        0x63
#define BQ4050_CMD_LIFETIME_DATA_BLOCK_5        0x64
#define BQ4050_CMD_MANUFACTURER_INFO            0x70
#define BQ4050_CMD_DA_STATUS_1                  0x71
#define BQ4050_CMD_DA_STATUS_2                  0x72

// BatteryStatus() (0x16) bit masks (SLUUAQ3A section 13.23)
#define BQ4050_BS_OCA       (1u << 15)  // overcharged alarm
#define BQ4050_BS_TCA       (1u << 14)  // terminate charge alarm
#define BQ4050_BS_OTA       (1u << 12)  // overtemperature alarm
#define BQ4050_BS_TDA       (1u << 11)  // terminate discharge alarm
#define BQ4050_BS_RCA       (1u << 9)   // remaining capacity alarm
#define BQ4050_BS_RTA       (1u << 8)   // remaining time alarm
#define BQ4050_BS_INIT      (1u << 7)   // gauge initialization active
#define BQ4050_BS_DSG       (1u << 6)   // 1 = discharging/relaxing, 0 = charging
#define BQ4050_BS_FC        (1u << 5)   // fully charged
#define BQ4050_BS_FD        (1u << 4)   // fully discharged
#define BQ4050_BS_EC_MASK   (0x000Fu)   // SBS error code, low nibble

// ManufacturingStatus() bit masks (high byte, as returned via MAC 0x0057)
#define BQ4050_MS_CAL_EN    (1u << 15)  // CALIBRATION mode enabled

// Manufacturer Access Command Codes (BQ4050-specific commands via 0x00 register)
//
// SEALED MODE AVAILABILITY:
// - Commands marked with [SEALED] are available in sealed mode
// - Unmarked commands require unsealed or full access mode
// - Most read commands are available in sealed mode
// - Most write/control commands require unsealed mode
// - Security and authentication commands require specific access levels
//
// USAGE: Write command to register 0x00, then read result from 0x00 (16-bit) or 0x23 (block data)
#define BQ4050_MAC_DEVICE_TYPE                  0x0001  // [SEALED] DeviceType - Read device identification
#define BQ4050_MAC_FIRMWARE_VERSION             0x0002  // [SEALED] FirmwareVersion - Read firmware info
#define BQ4050_MAC_HARDWARE_VERSION             0x0003  // [SEALED] HardwareVersion - Read hardware revision
#define BQ4050_MAC_IF_CHECKSUM                  0x0004  // [SEALED] IFChecksum - Instruction flash signature
#define BQ4050_MAC_STATIC_DF_SIGNATURE          0x0005  // [SEALED] StaticDFSignature - Static data flash checksum
#define BQ4050_MAC_ALL_DF_SIGNATURE             0x0009  // [SEALED] AllDFSignature - All data flash checksum
#define BQ4050_MAC_SHUTDOWN_MODE                0x0010  // [SEALED] ShutdownMode - Write command to shutdown
#define BQ4050_MAC_SLEEP_MODE                   0x0011  // SleepMode - Write command to enter sleep (unsealed only)
#define BQ4050_MAC_FUSE_TOGGLE                  0x001D  // FuseToggle - Write command (unsealed only)
#define BQ4050_MAC_PRECHARGE_FET_CONTROL        0x001E  // PrechargeFET - Write command (unsealed only)
#define BQ4050_MAC_CHARGE_FET_CONTROL           0x001F  // ChargeFET - Write command (unsealed only)
#define BQ4050_MAC_DISCHARGE_FET_CONTROL        0x0020  // DischargeFET - Write command (unsealed only)
#define BQ4050_MAC_FET_CONTROL                  0x0022  // FETControl - Write command (unsealed only)
#define BQ4050_MAC_LIFETIME_DATA_COLLECTION     0x0023  // LifetimeDataCollection - Write command (unsealed only)
#define BQ4050_MAC_PERMANENT_FAILURE            0x0024  // PermanentFailure - Write command (unsealed only)
#define BQ4050_MAC_BLACK_BOX_RECORDER           0x0025  // BlackBoxRecorder - Write command (unsealed only)
#define BQ4050_MAC_FUSE                         0x0026  // Fuse - Write command (unsealed only)
#define BQ4050_MAC_LIFETIME_DATA_RESET          0x0028  // LifetimeDataReset - Write command (unsealed only)
#define BQ4050_MAC_PERMANENT_FAILURE_DATA_RESET 0x0029  // PermanentFailureDataReset - Write command (unsealed only)
#define BQ4050_MAC_BLACK_BOX_RECORDER_RESET     0x002A  // BlackBoxRecorderReset - Write command (unsealed only)
#define BQ4050_MAC_CALIBRATION_MODE             0x002D  // CalibrationMode - Write command (unsealed only)
#define BQ4050_MAC_LIFETIME_DATA_FLUSH          0x002E  // LifetimeDataFlush - Write command (unsealed only)
#define BQ4050_MAC_LIFETIME_DATA_SPEEDUP_MODE   0x002F  // LifetimeDataSpeedUpMode - Write command (unsealed only)
#define BQ4050_MAC_SEAL_DEVICE                  0x0030  // SealDevice - Write command (unsealed only)
#define BQ4050_MAC_SECURITY_KEYS                0x0035  // SecurityKeys - Read/Write (unsealed only)
#define BQ4050_MAC_AUTHENTICATION_KEY           0x0037  // AuthenticationKey - Read/Write (full access only)
#define BQ4050_MAC_RESET_DEVICE                 0x0041  // DeviceReset - Write command (unsealed only)
// Status commands (available in sealed mode)
#define BQ4050_MAC_SAFETY_ALERT                 0x0050  // [SEALED] SafetyAlert - Read safety alerts
#define BQ4050_MAC_SAFETY_STATUS                0x0051  // [SEALED] SafetyStatus - Read safety status
#define BQ4050_MAC_PF_ALERT                     0x0052  // [SEALED] PFAlert - Read permanent failure alerts
#define BQ4050_MAC_PF_STATUS                    0x0053  // [SEALED] PFStatus - Read permanent failure status
#define BQ4050_MAC_OPERATION_STATUS             0x0054  // [SEALED] OperationStatus - Read operation status
#define BQ4050_MAC_CHARGING_STATUS              0x0055  // [SEALED] ChargingStatus - Read charging status
#define BQ4050_MAC_GAUGING_STATUS               0x0056  // [SEALED] GaugingStatus - Read gauging status
#define BQ4050_MAC_MANUFACTURING_STATUS         0x0057  // [SEALED] ManufacturingStatus - Read manufacturing status
#define BQ4050_MAC_AFE_REGISTER                 0x0058  // [SEALED] AFERegister - Read AFE register
#define BQ4050_MAC_LIFETIME_DATA_BLOCK_1        0x0060  // [SEALED] LifetimeDataBlock1 - Read lifetime data block 1
#define BQ4050_MAC_LIFETIME_DATA_BLOCK_2        0x0061  // [SEALED] LifetimeDataBlock2 - Read lifetime data block 2
#define BQ4050_MAC_LIFETIME_DATA_BLOCK_3        0x0062  // [SEALED] LifetimeDataBlock3 - Read lifetime data block 3
#define BQ4050_MAC_MANUFACTURER_INFO            0x0070  // [SEALED] ManufacturerInfo - Read manufacturer information
#define BQ4050_MAC_DA_STATUS_1                  0x0071  // [SEALED] DAStatus1 - Read DA status 1
#define BQ4050_MAC_DA_STATUS_2                  0x0072  // [SEALED] DAStatus2 - Read DA status 2
#define BQ4050_MAC_MANUFACTURER_INFO_2          0x007A  // [SEALED] ManufacturerInfo2 - Read additional manufacturer info
// Special commands
#define BQ4050_MAC_ROM_MODE                     0x0F00  // ROMMode - Write command (unsealed only)
#define BQ4050_MAC_EXIT_CALIBRATION_OUTPUT      0xF080  // ExitCalibrationOutput - Read/Write (unsealed only)
#define BQ4050_MAC_OUTPUT_CC_ADC_CALIBRATION    0xF081  // OutputCCandADCforCalibration - Read/Write (unsealed only)
// Data Flash Address Range
#define BQ4050_DATA_FLASH_START                 0x4000
#define BQ4050_DATA_FLASH_END                   0x5FFF
// Data Flash addresses used by calibration
#define BQ4050_DF_CC_OFFSET                     0x4010


int bq_sbs_read_block(uint8_t cmd, uint8_t *out, uint8_t len);
int bq_sbs_read_byte(uint8_t cmd, uint8_t *out);
int bq_sbs_read_word(uint8_t cmd, uint8_t *out);
int bq_read_u16(uint8_t cmd, uint16_t *out);
int bq_mac_cmd(uint16_t cmd);
int bq_mac_read(uint16_t cmd, uint8_t *out, uint8_t len);
int bq_mac_write(uint16_t cmd, const uint8_t *data, uint8_t len);
int bq_calibrate_start();
int bq_calibrate_stop();
