#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "product.h"

/* TPS I2C addresses are selected in product.h. */

#define TPS_REG_MODE                            0x03U
#define TPS_REG_CMD1                            0x08U
#define TPS_REG_DATA1                           0x09U
#define TPS_REG_INT_EVENT1                      0x14U
#define TPS_REG_INT_CLEAR1                      0x18U
#define TPS_REG_STATUS                          0x1AU
#define TPS_REG_PORT_CONFIGURATION              0x28U
#define TPS_REG_PORT_CONTROL                    0x29U
#define TPS_REG_BOOT_FLAGS                      0x2DU
#define TPS_REG_TX_SOURCE_CAPS                  0x32U
#define TPS_REG_TX_SINK_CAPS                    0x33U
#define TPS_REG_ACTIVE_PDO                      0x34U
#define TPS_REG_ACTIVE_RDO                      0x35U
#define TPS_REG_AUTO_NEGOTIATE_SINK             0x37U
#define TPS_REG_TYPEC_STATE                     0x69U

#define TPS_MODE_SIZE                           4U
#define TPS_COMMAND_SIZE                        4U
#define TPS_INT_EVENT_SIZE                      11U
#define TPS_STATUS_SIZE                         5U
#define TPS_PORT_CONFIGURATION_SIZE             16U
#define TPS_PORT_CONFIGURATION_USED_SIZE        2U
#define TPS_PORT_CONTROL_SIZE                   4U
#define TPS_BOOT_FLAGS_SIZE                     5U
#define TPS_TX_SOURCE_USED_SIZE                 31U
#define TPS_TX_SINK_USED_SIZE                   29U
#define TPS_ACTIVE_PDO_SIZE                     6U
#define TPS_ACTIVE_RDO_SIZE                     12U
#define TPS_AUTONEG_USED_SIZE                   15U
#define TPS_PATCH_PARAMETERS_SIZE               6U
#define TPS_TYPEC_STATE_SIZE                    4U

#define TPS_MODE_PTCH                           0x50544348UL
#define TPS_MODE_APP                            0x41505020UL

#define TPS_TASK_SUCCESS                        0x00U
#define TPS_TASK_TIMEOUT                        0x01U
#define TPS_TASK_REJECTED                       0x03U
#define TPS_TASK_RX_BUFFER_LOCKED               0x04U
#define TPS_TASK_RESULT_MASK                    0x0FU

#define TPS_POWER_ROLE_SINK                     0U
#define TPS_POWER_ROLE_SOURCE                   1U
#define TPS_POWER_ROLE_UNKNOWN                  0xFFU

#define TPS_STATUS_PLUG_PRESENT                 (1U << 0)
#define TPS_STATUS_PORT_ROLE_SOURCE             (1U << 5)
#define TPS_STATUS_VBUS_BYTE                    2U
#define TPS_STATUS_VBUS_SHIFT                   4U
#define TPS_STATUS_VBUS_MASK                    (0x03U << TPS_STATUS_VBUS_SHIFT)

#define TPS_VBUS_STATUS_SAFE0V                  0U
#define TPS_VBUS_STATUS_SAFE5V                  1U
#define TPS_VBUS_STATUS_EXPECTED                2U
#define TPS_VBUS_STATUS_OUTSIDE_LIMITS          3U

#define TPS_BOOT_PATCH_HEADER_ERROR_BYTE        0U
#define TPS_BOOT_PATCH_HEADER_ERROR             (1U << 0)
#define TPS_BOOT_DEAD_BATTERY                    (1U << 2)
#define TPS_BOOT_PATCH_DOWNLOAD_ERROR_BYTE      1U
#define TPS_BOOT_PATCH_DOWNLOAD_ERROR           (1U << 2)
#define TPS_BOOT_PATCH_SOURCE_BYTE              3U
#define TPS_BOOT_PATCH_SOURCE_SHIFT             5U
#define TPS_BOOT_PATCH_SOURCE_MASK              0x07U
#define TPS_BOOT_PATCH_SOURCE_NONE              0U
#define TPS_BOOT_PATCH_SOURCE_EEPROM            5U
#define TPS_BOOT_PATCH_SOURCE_I2C               6U

#define TPS_TYPEC_STATE_MACHINE_MASK            0x03U
#define TPS_TYPEC_STATE_MACHINE_DRP             0x02U
#define TPS_TYPEC_SUPPORT_OPTIONS_MASK          0x03U
#define TPS_TYPEC_SUPPORT_TRY_SRC               0x01U

#define TPS_INITIATE_SWAP_TO_SOURCE             (1U << 7)
#define TPS_PROCESS_SWAP_TO_SOURCE              (1U << 6)
#define TPS_INITIATE_SWAP_TO_SINK               (1U << 5)
#define TPS_PROCESS_SWAP_TO_SINK                (1U << 4)

#define TPS_PDO_FIXED                           0U
#define TPS_PDO_BATTERY                         1U
#define TPS_PDO_VARIABLE                        2U
#define TPS_PDO_APDO                            3U
#define TPS_APDO_PPS                            0U
#define TPS_MAX_PDOS                            7U
#define TPS_PDO_COUNT_MASK                      0x07U
#define TPS_PDO_SIZE                            4U
#define TPS_PDO_TYPE_SHIFT                      30U
#define TPS_PDO_TYPE_MASK                       0x03UL
#define TPS_SPR_MAX_VOLTAGE_MV                  20000U
#define TPS_SPR_MAX_CURRENT_MA                  5000U
#define TPS_PP5V_MAX_CURRENT_MA                 3000U
#define TPS_FIXED_PDO_FLAGS_MASK                0x3FF00000UL
#define TPS_FIXED_PDO_DUAL_ROLE_POWER           (1UL << 29)
#define TPS_FIXED_PDO_VOLTAGE_SHIFT             10U
#define TPS_FIXED_PDO_VOLTAGE_MASK              0x3FFUL
#define TPS_FIXED_PDO_VOLTAGE_STEP_MV           50U
#define TPS_FIXED_PDO_CURRENT_STEP_MA           10U

#define TPS_SOURCE_PATH_PP5V                    0U
#define TPS_SOURCE_PATH_PPHV                    2U
#define TPS_SOURCE_PATH_FIRST_BIT               8U
#define TPS_SOURCE_PATH_WIDTH                   2U
#define TPS_SOURCE_FIRST_PDO_BYTE               3U
#define TPS_SINK_FIRST_PDO_BYTE                 1U

#define TPS_RDO_OBJECT_POSITION_SHIFT           28U
#define TPS_RDO_OBJECT_POSITION_MASK            0x0FUL
#define TPS_RDO_OPERATING_SHIFT                 10U
#define TPS_RDO_OPERATING_MASK                  0x3FFUL
#define TPS_RDO_CURRENT_STEP_MA                 10U
#define TPS_RDO_POWER_STEP_MW                   250U

#define TPS_APDO_TYPE_SHIFT                     28U
#define TPS_APDO_TYPE_MASK                      0x03UL
#define TPS_PPS_RDO_VOLTAGE_SHIFT               9U
#define TPS_PPS_RDO_VOLTAGE_MASK                0xFFFUL
#define TPS_PPS_RDO_VOLTAGE_STEP_MV             20U
#define TPS_PPS_RDO_CURRENT_MASK                0x7FUL
#define TPS_PPS_RDO_CURRENT_STEP_MA             50U

#define TPS_AUTONEG_PRIORITY_BIT                0U
#define TPS_AUTONEG_PPS_OPTIONS_BIT             2U
#define TPS_AUTONEG_PPS_OPTIONS_WIDTH           4U
#define TPS_AUTONEG_MIN_POWER_BIT               22U
#define TPS_AUTONEG_MAX_VOLTAGE_BIT             32U
#define TPS_AUTONEG_MIN_VOLTAGE_BIT             42U
#define TPS_AUTONEG_MISMATCH_POWER_BIT          52U
#define TPS_AUTONEG_VALUE_WIDTH                 10U
#define TPS_AUTONEG_VALUE_MAX                   0x3FFUL
#define TPS_AUTONEG_POWER_STEP_MW               250U
#define TPS_AUTONEG_VOLTAGE_STEP_MV             50U

#define TPS_CONTRACT_EVENT_BYTE                 1U
#define TPS_NEW_CONTRACT_AS_CONSUMER            (1U << 4)
#define TPS_NEW_CONTRACT_AS_PROVIDER            (1U << 5)

#define TPS_READY_FOR_PATCH_BYTE                10U
#define TPS_READY_FOR_PATCH                     (1U << 1)

#define TPS_PBMS_RETRIES                        5U
#define TPS_PBMS_DELAY_MS                       5U
#define TPS_PATCH_BURST_SETTLE_MS               1U
#define TPS_COMMAND_POLLS                       500U
#define TPS_COMMAND_POLL_MS                     1U
#define TPS_BOOT_POLLS                          100U
#define TPS_BOOT_POLL_MS                        10U
#define TPS_PATCH_READY_POLLS                   100U
#define TPS_PATCH_READY_POLL_MS                 10U
#define TPS_APP_POLLS                           50U
#define TPS_APP_POLL_MS                         10U
#define TPS_CONTRACT_POLLS                      200U
#define TPS_CONTRACT_DELAY_MS                   10U
#define TPS_PORT_RECONNECT_DELAY_MS             100U
#define TPS_PATCH_COMPLETE_DELAY_MS             20U
#define TPS_PATCH_START_TIMEOUT                 0x32U

#define TPS_TYPEC_PORT_STATE_BYTE               3U
#define TPS_TYPEC_STATE_DISABLED                0x00U
#define TPS_TYPEC_STATE_TRY_SOURCE              0x45U
#define TPS_TYPEC_STATE_TRY_WAIT_SINK           0x4EU
#define TPS_TYPEC_STATE_TRY_SINK                0x4FU
#define TPS_TYPEC_STATE_TRY_WAIT_SOURCE         0x50U
#define TPS_TYPEC_STATE_ATTACHED_SOURCE         0x60U
#define TPS_TYPEC_STATE_ATTACHED_SINK           0x61U
#define TPS_TYPEC_STATE_ATTACH_WAIT_SOURCE      0x64U
#define TPS_TYPEC_STATE_ATTACH_WAIT_SINK        0x65U
#define TPS_TYPEC_STATE_UNATTACHED_SINK         0x66U
#define TPS_TYPEC_STATE_UNATTACHED_SOURCE       0x67U

typedef struct {
    uint8_t plug_present;
    /* Raw STATUS role, including while the Type-C state is changing. */
    uint8_t port_role;
    uint8_t vbus_status;
} tps_port_state_t;

typedef struct {
    uint8_t valid;
    uint8_t role;
    uint8_t supply_type;
    uint32_t voltage_mv;
    uint32_t current_ma;
    uint32_t power_mw;
    uint32_t pdo;
    uint32_t rdo;
} tps_contract_t;

/* The application owns the generated firmware image and passes it to the
 * device driver explicitly. */
int tps_apply_patch(const uint8_t *firmware, size_t firmware_size);
int tps_apply_source_policy(const uint16_t voltage_mv[],
                            const uint16_t current_ma[],
                            uint8_t count);
int tps_apply_sink_policy(uint16_t minimum_voltage_mv,
                          uint16_t maximum_voltage_mv,
                          uint32_t minimum_required_power_mw,
                          uint32_t capability_mismatch_power_mw,
                          uint8_t prefer_higher_voltage);
int tps_request_power_role(uint8_t role);
int tps_read_port_state(tps_port_state_t *port_state);
int tps_read_typec_state(uint8_t *typec_state);
int tps_read_port_status(uint8_t *plug_present, uint8_t *power_role);
int tps_read_contract(uint8_t *role,
                      uint32_t *voltage_mv,
                      uint32_t *current_ma,
                      uint32_t *power_mw);
