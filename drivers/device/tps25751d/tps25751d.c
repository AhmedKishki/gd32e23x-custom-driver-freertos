#include "tps25751d.h"
#include "rc.h"
#include "i2c.h"

#include "FreeRTOS.h"
#include "task.h"

#include <string.h>

#if !defined(TPS_I2C_ADDRESS) || !defined(TPS_PATCH_I2C_ADDRESS_7BIT)
#error "tps25751d requires TPS_I2C_ADDRESS and TPS_PATCH_I2C_ADDRESS_7BIT in product.h"
#endif

_Static_assert((TPS_I2C_ADDRESS & 1U) == 0U && TPS_I2C_ADDRESS <= 0xFEU,
               "TPS_I2C_ADDRESS must be an 8-bit I2C write address");
_Static_assert(TPS_PATCH_I2C_ADDRESS_7BIT <= 0x7FU,
               "TPS_PATCH_I2C_ADDRESS_7BIT must be a 7-bit I2C address");

static uint32_t tps_read_u32_le(const uint8_t *data)
{
    return (uint32_t)data[0] |
           ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

static void tps_write_u32_le(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

static void tps_write_bits_le(uint8_t *data,
                              uint8_t first_bit,
                              uint8_t width,
                              uint32_t value)
{
    for (uint8_t bit = 0U; bit < width; bit++) {
        const uint8_t target = (uint8_t)(first_bit + bit);
        const uint8_t mask = (uint8_t)(1U << (target % 8U));

        if ((value & (1UL << bit)) != 0U) {
            data[target / 8U] |= mask;
        } else {
            data[target / 8U] &= (uint8_t)~mask;
        }
    }
}

static bool tps_is_transition_error(int rc)
{
    return (rc == I2C_ERR_ACK) ||
           (rc == I2C_ERR_NACK) ||
           (rc == I2C_ERR_BUS) ||
           (rc == I2C_ERR_RECOVERY) ||
           (rc == I2C_ERR_PROTOCOL) ||
           (rc == TIMEOUT);
}

static int tps_write_verified(uint8_t reg,
                              const uint8_t *data,
                              uint8_t size)
{
    uint8_t readback[TPS_TX_SOURCE_USED_SIZE];
    int rc = i2c_smbus_write_block(TPS_I2C_ADDRESS, reg, data, size);

    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, reg, readback, size);
    if (rc != OK) {
        return rc;
    }

    return (memcmp(data, readback, size) == 0) ? OK : FAULT;
}

static int tps_task_result_to_error(uint8_t result)
{
    switch (result & TPS_TASK_RESULT_MASK) {
        case TPS_TASK_SUCCESS:
            return OK;
        case TPS_TASK_TIMEOUT:
            return BUSY;
        case TPS_TASK_REJECTED:
        case TPS_TASK_RX_BUFFER_LOCKED:
            return FAULT;
        default:
            return FAULT;
    }
}

static int tps_start_4cc(const uint8_t command[TPS_COMMAND_SIZE])
{
    static const uint8_t idle[TPS_COMMAND_SIZE] = { 0U };
    uint8_t state[TPS_COMMAND_SIZE];
    int rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_CMD1,
                                  state, sizeof(state));

    if (rc != OK) {
        return rc;
    }
    if (memcmp(state, idle, sizeof(state)) != 0) {
        return BUSY;
    }

    return i2c_smbus_write_block(TPS_I2C_ADDRESS, TPS_REG_CMD1,
                                 command, TPS_COMMAND_SIZE);
}

static int tps_execute_4cc(const uint8_t command[TPS_COMMAND_SIZE],
                           bool has_standard_result)
{
    static const uint8_t idle[TPS_COMMAND_SIZE] = { 0U };
    static const uint8_t invalid[TPS_COMMAND_SIZE] = { '!', 'C', 'M', 'D' };
    uint8_t state[TPS_COMMAND_SIZE];
    uint8_t result;
    int rc = tps_start_4cc(command);

    if (rc != OK) {
        return rc;
    }

    for (uint16_t poll = 0U; poll < TPS_COMMAND_POLLS; poll++) {
        vTaskDelay(pdMS_TO_TICKS(TPS_COMMAND_POLL_MS));

        rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_CMD1,
                                  state, sizeof(state));
        if (rc != OK) {
            return rc;
        }
        if (memcmp(state, idle, sizeof(state)) == 0) {
            if (!has_standard_result) {
                return OK;
            }

            vTaskDelay(pdMS_TO_TICKS(TPS_COMMAND_POLL_MS));
            rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_DATA1,
                                      &result, 1U);
            return (rc == OK) ? tps_task_result_to_error(result) : rc;
        }
        if (memcmp(state, invalid, sizeof(state)) == 0) {
            return FAULT;
        }
        if (memcmp(state, command, sizeof(state)) != 0) {
            return FAULT;
        }
    }

    return BUSY;
}

static int tps_read_mode(uint32_t *mode)
{
    uint8_t data[TPS_MODE_SIZE];
    const int rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_MODE,
                                        data, sizeof(data));

    if (rc != OK) {
        return rc;
    }

    *mode = ((uint32_t)data[0] << 24) |
            ((uint32_t)data[1] << 16) |
            ((uint32_t)data[2] << 8) |
            data[3];
    return OK;
}

static int tps_read_boot_flags(uint8_t *dead_battery,
                               uint8_t *patch_source)
{
    uint8_t flags[TPS_BOOT_FLAGS_SIZE];
    int rc = i2c_smbus_read_block(TPS_I2C_ADDRESS,
                                  TPS_REG_BOOT_FLAGS,
                                  flags, sizeof(flags));

    if (rc != OK) {
        return rc;
    }
    if (((flags[TPS_BOOT_PATCH_HEADER_ERROR_BYTE] &
          TPS_BOOT_PATCH_HEADER_ERROR) != 0U) ||
        ((flags[TPS_BOOT_PATCH_DOWNLOAD_ERROR_BYTE] &
          TPS_BOOT_PATCH_DOWNLOAD_ERROR) != 0U)) {
        return FAULT;
    }

    *dead_battery =
        ((flags[0] & TPS_BOOT_DEAD_BATTERY) != 0U) ? 1U : 0U;
    *patch_source =
        (uint8_t)((flags[TPS_BOOT_PATCH_SOURCE_BYTE] >>
                   TPS_BOOT_PATCH_SOURCE_SHIFT) &
                  TPS_BOOT_PATCH_SOURCE_MASK);
    return OK;
}

static int tps_read_stable_mode(uint32_t *mode)
{
    int rc = BUSY;

    for (uint16_t poll = 0U; poll < TPS_BOOT_POLLS; poll++) {
        rc = tps_read_mode(mode);
        if (rc == OK) {
            if ((*mode == TPS_MODE_PTCH) || (*mode == TPS_MODE_APP)) {
                return OK;
            }
        } else if (!tps_is_transition_error(rc)) {
            return rc;
        }

        vTaskDelay(pdMS_TO_TICKS(TPS_BOOT_POLL_MS));
    }

    return (rc == OK) ? BUSY : rc;
}

static int tps_wait_ready_for_patch(void)
{
    uint8_t events[TPS_INT_EVENT_SIZE];
    uint32_t mode;
    int rc = BUSY;

    for (uint16_t poll = 0U; poll < TPS_PATCH_READY_POLLS; poll++) {
        rc = i2c_smbus_read_block(TPS_I2C_ADDRESS,
                                  TPS_REG_INT_EVENT1,
                                  events, sizeof(events));
        if (rc == OK) {
            if ((events[TPS_READY_FOR_PATCH_BYTE] &
                 TPS_READY_FOR_PATCH) != 0U) {
                rc = tps_read_mode(&mode);
                if ((rc == OK) && (mode == TPS_MODE_PTCH)) {
                    return OK;
                }
                if ((rc != OK) && !tps_is_transition_error(rc)) {
                    return rc;
                }
            }
        } else if (!tps_is_transition_error(rc)) {
            return rc;
        }

        vTaskDelay(pdMS_TO_TICKS(TPS_PATCH_READY_POLL_MS));
    }

    return (rc == OK) ? BUSY : rc;
}

static int tps_go_to_patch_mode(void)
{
    static const uint8_t command[TPS_COMMAND_SIZE] =
        { 'G', 'O', '2', 'P' };
    int rc = tps_start_4cc(command);

    return (rc == OK) ? tps_wait_ready_for_patch() : rc;
}

static int tps_wait_for_app(void)
{
    uint32_t mode;
    int rc = BUSY;

    for (uint16_t poll = 0U; poll < TPS_APP_POLLS; poll++) {
        rc = tps_read_mode(&mode);
        if ((rc == OK) && (mode == TPS_MODE_APP)) {
            return OK;
        }
        if ((rc != OK) && !tps_is_transition_error(rc)) {
            return rc;
        }

        vTaskDelay(pdMS_TO_TICKS(TPS_APP_POLL_MS));
    }

    return (rc == OK) ? BUSY : rc;
}

static int tps_clear_dead_battery_flag(void)
{
    static const uint8_t command[TPS_COMMAND_SIZE] =
        { 'D', 'B', 'f', 'g' };
    uint8_t dead_battery;
    uint8_t patch_source;
    int rc = tps_read_boot_flags(&dead_battery, &patch_source);

    if ((rc != OK) || (dead_battery == 0U)) {
        return rc;
    }

    rc = tps_execute_4cc(command, false);
    if ((rc != OK) && !tps_is_transition_error(rc)) {
        return rc;
    }

    for (uint16_t poll = 0U; poll < TPS_APP_POLLS; poll++) {
        rc = tps_read_boot_flags(&dead_battery, &patch_source);
        if ((rc == OK) && (dead_battery == 0U)) {
            return OK;
        }
        if ((rc != OK) && !tps_is_transition_error(rc)) {
            return rc;
        }

        vTaskDelay(pdMS_TO_TICKS(TPS_APP_POLL_MS));
    }

    return (rc == OK) ? FAULT : rc;
}

static int tps_set_first_pdo_dual_role(uint8_t reg,
                                       uint8_t size,
                                       uint8_t pdo_byte)
{
    uint8_t data[TPS_TX_SOURCE_USED_SIZE];
    uint32_t pdo;
    int rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, reg, data, size);

    if (rc != OK) {
        return rc;
    }
    if (((data[0] & TPS_PDO_COUNT_MASK) == 0U) ||
        (((tps_read_u32_le(&data[pdo_byte]) >> TPS_PDO_TYPE_SHIFT) &
          TPS_PDO_TYPE_MASK) != TPS_PDO_FIXED)) {
        return FAULT;
    }

    pdo = tps_read_u32_le(&data[pdo_byte]) |
          TPS_FIXED_PDO_DUAL_ROLE_POWER;
    tps_write_u32_le(&data[pdo_byte], pdo);

    rc = i2c_smbus_write_block(TPS_I2C_ADDRESS, reg, data, size);
    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, reg, data, size);
    if (rc != OK) {
        return rc;
    }

    return (tps_read_u32_le(&data[pdo_byte]) == pdo) ? OK : FAULT;
}

static int tps_apply_dual_role_source_preference(void)
{
    uint8_t control[TPS_PORT_CONTROL_SIZE];
    uint8_t config[TPS_PORT_CONFIGURATION_USED_SIZE];
    int rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_PORT_CONTROL,
                                  control, sizeof(control));

    if (rc != OK) {
        return rc;
    }

    control[0] &= (uint8_t)~(TPS_INITIATE_SWAP_TO_SOURCE |
                             TPS_INITIATE_SWAP_TO_SINK);
    control[0] |= TPS_PROCESS_SWAP_TO_SOURCE |
                  TPS_PROCESS_SWAP_TO_SINK;

    rc = tps_write_verified(TPS_REG_PORT_CONTROL,
                            control, sizeof(control));
    if (rc != OK) {
        return rc;
    }

    rc = tps_set_first_pdo_dual_role(TPS_REG_TX_SOURCE_CAPS,
                                     TPS_TX_SOURCE_USED_SIZE,
                                     TPS_SOURCE_FIRST_PDO_BYTE);
    if (rc != OK) {
        return rc;
    }

    rc = tps_set_first_pdo_dual_role(TPS_REG_TX_SINK_CAPS,
                                     TPS_TX_SINK_USED_SIZE,
                                     TPS_SINK_FIRST_PDO_BYTE);
    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS,
                              TPS_REG_PORT_CONFIGURATION,
                              config, sizeof(config));
    if (rc != OK) {
        return rc;
    }

    if (((config[0] & TPS_TYPEC_STATE_MACHINE_MASK) ==
         TPS_TYPEC_STATE_MACHINE_DRP) &&
        ((config[1] & TPS_TYPEC_SUPPORT_OPTIONS_MASK) ==
         TPS_TYPEC_SUPPORT_TRY_SRC)) {
        return OK;
    }

    config[0] =
        (uint8_t)((config[0] &
                   (uint8_t)~TPS_TYPEC_STATE_MACHINE_MASK) |
                  TPS_TYPEC_STATE_MACHINE_DRP);
    config[1] =
        (uint8_t)((config[1] &
                   (uint8_t)~TPS_TYPEC_SUPPORT_OPTIONS_MASK) |
                  TPS_TYPEC_SUPPORT_TRY_SRC);

    rc = tps_write_verified(TPS_REG_PORT_CONFIGURATION,
                            config, sizeof(config));
    if (rc == OK) {
        vTaskDelay(pdMS_TO_TICKS(TPS_PORT_RECONNECT_DELAY_MS));
    }
    return rc;
}

static int tps_read_contract_data(tps_contract_t *contract)
{
    tps_port_state_t port;
    uint8_t pdo_data[TPS_ACTIVE_PDO_SIZE];
    uint8_t rdo_data[TPS_ACTIVE_RDO_SIZE];
    int rc;

    memset(contract, 0, sizeof(*contract));
    contract->role = TPS_POWER_ROLE_UNKNOWN;

    rc = tps_read_port_state(&port);
    if (rc != OK) {
        return rc;
    }
    if (port.plug_present == 0U) {
        return BUSY;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_ACTIVE_PDO,
                              pdo_data, sizeof(pdo_data));
    if (rc != OK) {
        return rc;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_ACTIVE_RDO,
                              rdo_data, sizeof(rdo_data));
    if (rc != OK) {
        return rc;
    }

    contract->pdo = tps_read_u32_le(pdo_data);
    contract->rdo = tps_read_u32_le(rdo_data);

    if ((contract->pdo == 0U) ||
        (contract->rdo == 0U) ||
        (((contract->rdo >> TPS_RDO_OBJECT_POSITION_SHIFT) &
          TPS_RDO_OBJECT_POSITION_MASK) == 0U)) {
        return BUSY;
    }

    contract->role = port.port_role;
    contract->supply_type =
        (uint8_t)((contract->pdo >> TPS_PDO_TYPE_SHIFT) &
                  TPS_PDO_TYPE_MASK);

    if (contract->supply_type == TPS_PDO_FIXED) {
        contract->voltage_mv =
            ((contract->pdo >> TPS_FIXED_PDO_VOLTAGE_SHIFT) &
             TPS_FIXED_PDO_VOLTAGE_MASK) *
            TPS_FIXED_PDO_VOLTAGE_STEP_MV;
        contract->current_ma =
            ((contract->rdo >> TPS_RDO_OPERATING_SHIFT) &
             TPS_RDO_OPERATING_MASK) *
            TPS_RDO_CURRENT_STEP_MA;
        contract->power_mw =
            (contract->voltage_mv * contract->current_ma) / 1000U;
    } else if (contract->supply_type == TPS_PDO_BATTERY) {
        contract->power_mw =
            ((contract->rdo >> TPS_RDO_OPERATING_SHIFT) &
             TPS_RDO_OPERATING_MASK) *
            TPS_RDO_POWER_STEP_MW;
    } else if (contract->supply_type == TPS_PDO_VARIABLE) {
        contract->current_ma =
            ((contract->rdo >> TPS_RDO_OPERATING_SHIFT) &
             TPS_RDO_OPERATING_MASK) *
            TPS_RDO_CURRENT_STEP_MA;
    } else {
        if (((contract->pdo >> TPS_APDO_TYPE_SHIFT) &
             TPS_APDO_TYPE_MASK) != TPS_APDO_PPS) {
            return FAULT;
        }

        contract->voltage_mv =
            ((contract->rdo >> TPS_PPS_RDO_VOLTAGE_SHIFT) &
             TPS_PPS_RDO_VOLTAGE_MASK) *
            TPS_PPS_RDO_VOLTAGE_STEP_MV;
        contract->current_ma =
            (contract->rdo & TPS_PPS_RDO_CURRENT_MASK) *
            TPS_PPS_RDO_CURRENT_STEP_MA;
        contract->power_mw =
            (contract->voltage_mv * contract->current_ma) / 1000U;
    }

    contract->valid = 1U;
    return OK;
}

static int tps_clear_contract_event(uint8_t event)
{
    uint8_t clear[TPS_INT_EVENT_SIZE] = { 0U };

    clear[TPS_CONTRACT_EVENT_BYTE] = event;
    return i2c_smbus_write_block(TPS_I2C_ADDRESS, TPS_REG_INT_CLEAR1,
                                 clear, sizeof(clear));
}

static int tps_wait_contract_event(uint8_t event,
                                   tps_contract_t *contract)
{
    uint8_t events[TPS_INT_EVENT_SIZE];
    int rc;

    for (uint16_t poll = 0U; poll < TPS_CONTRACT_POLLS; poll++) {
        vTaskDelay(pdMS_TO_TICKS(TPS_CONTRACT_DELAY_MS));

        rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_INT_EVENT1,
                                  events, sizeof(events));
        if (rc != OK) {
            return rc;
        }
        if ((events[TPS_CONTRACT_EVENT_BYTE] & event) != 0U) {
            rc = tps_clear_contract_event(event);
            return (rc == OK) ? tps_read_contract_data(contract) : rc;
        }
    }

    return BUSY;
}

static int tps_renegotiate(const uint8_t command[TPS_COMMAND_SIZE],
                           uint8_t event,
                           tps_contract_t *contract)
{
    int rc = tps_clear_contract_event(event);

    if (rc != OK) {
        return rc;
    }

    rc = tps_execute_4cc(command, true);
    return (rc == OK) ? tps_wait_contract_event(event, contract) : rc;
}

static int tps_activate_sink_policy(
    const uint8_t command[TPS_COMMAND_SIZE],
    uint16_t minimum_voltage_mv,
    uint16_t maximum_voltage_mv)
{
    tps_contract_t contract;
    int rc = tps_clear_contract_event(TPS_NEW_CONTRACT_AS_CONSUMER);

    if (rc != OK) {
        return rc;
    }

    rc = tps_execute_4cc(command, true);
    if (rc != OK) {
        return rc;
    }

    rc = tps_wait_contract_event(TPS_NEW_CONTRACT_AS_CONSUMER, &contract);
    if (rc != BUSY) {
        return rc;
    }

    rc = tps_read_contract_data(&contract);
    if (rc != OK) {
        return rc;
    }

    if (((contract.supply_type == TPS_PDO_FIXED) ||
         (contract.supply_type == TPS_PDO_APDO)) &&
        (contract.voltage_mv >= minimum_voltage_mv) &&
        (contract.voltage_mv <= maximum_voltage_mv)) {
        return OK;
    }

    return BUSY;
}

static int tps_start_patch(uint32_t firmware_size)
{
    static const uint8_t command[TPS_COMMAND_SIZE] = { 'P', 'B', 'M', 's' };
    static const uint8_t zeros[TPS_PATCH_PARAMETERS_SIZE] = { 0U };
    uint8_t data[TPS_PATCH_PARAMETERS_SIZE];
    uint8_t readback[TPS_PATCH_PARAMETERS_SIZE];
    uint8_t result;
    int rc;

    tps_write_u32_le(data, firmware_size);
    data[4] = TPS_PATCH_I2C_ADDRESS_7BIT;
    data[5] = TPS_PATCH_START_TIMEOUT;

    for (uint8_t attempt = 0U; attempt < TPS_PBMS_RETRIES; attempt++) {
        rc = i2c_smbus_write_block(TPS_I2C_ADDRESS, TPS_REG_DATA1,
                                   data, sizeof(data));
        if (rc != OK) {
            return rc;
        }

        vTaskDelay(pdMS_TO_TICKS(TPS_PBMS_DELAY_MS));

        rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_DATA1,
                                  readback, sizeof(readback));
        if (rc != OK) {
            return rc;
        }
        if (memcmp(readback, zeros, sizeof(readback)) == 0) {
            continue;
        }
        if (memcmp(readback, data, sizeof(readback)) != 0) {
            return FAULT;
        }

        rc = tps_execute_4cc(command, false);
        if (rc != OK) {
            return rc;
        }

        rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_DATA1,
                                  &result, 1U);
        return (rc == OK) ? ((result == 0U) ? OK : FAULT) : rc;
    }

    return BUSY;
}

static int tps_finish_patch(void)
{
    static const uint8_t command[TPS_COMMAND_SIZE] = { 'P', 'B', 'M', 'c' };

    return tps_execute_4cc(command, false);
}

static int tps_finish_app_startup(void)
{
    uint8_t dead_battery;
    uint8_t patch_source;
    int rc = tps_read_boot_flags(&dead_battery, &patch_source);

    if (rc != OK) {
        return rc;
    }
    if (patch_source == TPS_BOOT_PATCH_SOURCE_NONE) {
        return FAULT;
    }

    /* VIN_3V3 must be stable before this function is called. */
    rc = tps_clear_dead_battery_flag();
    return (rc == OK) ? tps_apply_dual_role_source_preference() : rc;
}

int tps_apply_patch(const uint8_t *firmware, size_t firmware_size)
{
    uint8_t dead_battery;
    uint8_t patch_source;
    uint32_t mode;
    int rc;

    if ((firmware == NULL) || (firmware_size == 0U) ||
        (firmware_size > UINT32_MAX)) {
        return BADPARAM;
    }

    rc = tps_read_stable_mode(&mode);

    if (rc != OK) {
        return rc;
    }

    if (mode == TPS_MODE_APP) {
        rc = tps_read_boot_flags(&dead_battery, &patch_source);
        if (rc != OK) {
            return rc;
        }
        if (patch_source != TPS_BOOT_PATCH_SOURCE_NONE) {
            return tps_finish_app_startup();
        }

        /*
         * With a pre-connected source, ADCIN NegotiateHighVoltage can
         * enter the ROM application before the MCU starts. Return to
         * PTCH so the MCU-provided configuration is actually loaded.
         */
        rc = tps_go_to_patch_mode();
        if (rc != OK) {
            return rc;
        }
    } else {
        rc = tps_wait_ready_for_patch();
        if (rc != OK) {
            return rc;
        }
    }

    rc = tps_start_patch((uint32_t)firmware_size);
    if (rc != OK) {
        return rc;
    }

    rc = i2c_write_burst((uint8_t)(TPS_PATCH_I2C_ADDRESS_7BIT << 1),
                         firmware, firmware_size);
    if (rc != OK) {
        return rc;
    }

    vTaskDelay(pdMS_TO_TICKS(TPS_PATCH_BURST_SETTLE_MS));

    rc = tps_finish_patch();
    if (rc != OK) {
        return rc;
    }

    vTaskDelay(pdMS_TO_TICKS(TPS_PATCH_COMPLETE_DELAY_MS));

    rc = tps_wait_for_app();
    return (rc == OK) ? tps_finish_app_startup() : rc;
}

int tps_apply_source_policy(const uint16_t voltage_mv[],
                            const uint16_t current_ma[],
                            uint8_t count)
{
    static const uint8_t command[TPS_COMMAND_SIZE] = { 'S', 'S', 'r', 'C' };
    tps_port_state_t port;
    tps_contract_t contract;
    uint8_t data[TPS_TX_SOURCE_USED_SIZE];
    uint32_t first_pdo_flags;
    int rc;

    if ((voltage_mv == NULL) || (current_ma == NULL) ||
        (count == 0U) || (count > TPS_MAX_PDOS) ||
        (voltage_mv[0] != 5000U)) {
        return BADPARAM;
    }

    for (uint8_t i = 0U; i < count; i++) {
        if ((voltage_mv[i] < 5000U) ||
            (voltage_mv[i] > TPS_SPR_MAX_VOLTAGE_MV) ||
            (current_ma[i] == 0U) ||
            (current_ma[i] > TPS_SPR_MAX_CURRENT_MA) ||
            ((voltage_mv[i] % TPS_FIXED_PDO_VOLTAGE_STEP_MV) != 0U) ||
            ((current_ma[i] % TPS_FIXED_PDO_CURRENT_STEP_MA) != 0U) ||
            ((i != 0U) && (voltage_mv[i] <= voltage_mv[i - 1U]))) {
            return BADPARAM;
        }
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS,
                              TPS_REG_TX_SOURCE_CAPS,
                              data, sizeof(data));
    if (rc != OK) {
        return rc;
    }

    first_pdo_flags =
        (tps_read_u32_le(&data[TPS_SOURCE_FIRST_PDO_BYTE]) &
         TPS_FIXED_PDO_FLAGS_MASK) |
        TPS_FIXED_PDO_DUAL_ROLE_POWER;

    memset(data, 0, sizeof(data));
    data[0] = count;

    for (uint8_t i = 0U; i < count; i++) {
        const uint8_t path =
            ((voltage_mv[i] == 5000U) &&
             (current_ma[i] <= TPS_PP5V_MAX_CURRENT_MA))
                ? TPS_SOURCE_PATH_PP5V
                : TPS_SOURCE_PATH_PPHV;
        const uint32_t pdo =
            ((i == 0U) ? first_pdo_flags : 0U) |
            (((uint32_t)voltage_mv[i] /
              TPS_FIXED_PDO_VOLTAGE_STEP_MV) <<
             TPS_FIXED_PDO_VOLTAGE_SHIFT) |
            ((uint32_t)current_ma[i] /
             TPS_FIXED_PDO_CURRENT_STEP_MA);

        tps_write_bits_le(
            data,
            (uint8_t)(TPS_SOURCE_PATH_FIRST_BIT +
                      (TPS_SOURCE_PATH_WIDTH * i)),
            TPS_SOURCE_PATH_WIDTH,
            path);
        tps_write_u32_le(
            &data[TPS_SOURCE_FIRST_PDO_BYTE + (TPS_PDO_SIZE * i)],
            pdo);
    }

    rc = tps_write_verified(TPS_REG_TX_SOURCE_CAPS,
                            data, sizeof(data));
    if (rc != OK) {
        return rc;
    }

    rc = tps_read_port_state(&port);
    if (rc != OK) {
        return rc;
    }
    if ((port.plug_present == 0U) ||
        (port.port_role != TPS_POWER_ROLE_SOURCE)) {
        return OK;
    }

    return tps_renegotiate(command,
                           TPS_NEW_CONTRACT_AS_PROVIDER,
                           &contract);
}

int tps_apply_sink_policy(uint16_t minimum_voltage_mv,
                          uint16_t maximum_voltage_mv,
                          uint32_t minimum_required_power_mw,
                          uint32_t capability_mismatch_power_mw,
                          uint8_t prefer_higher_voltage)
{
    static const uint8_t command[TPS_COMMAND_SIZE] = { 'A', 'N', 'e', 'g' };
    tps_port_state_t port;
    uint8_t data[TPS_AUTONEG_USED_SIZE];
    int rc;

    if ((minimum_voltage_mv < 5000U) ||
        (minimum_voltage_mv > maximum_voltage_mv) ||
        (maximum_voltage_mv > TPS_SPR_MAX_VOLTAGE_MV) ||
        ((minimum_voltage_mv % TPS_AUTONEG_VOLTAGE_STEP_MV) != 0U) ||
        ((maximum_voltage_mv % TPS_AUTONEG_VOLTAGE_STEP_MV) != 0U) ||
        ((minimum_required_power_mw % TPS_AUTONEG_POWER_STEP_MW) != 0U) ||
        ((capability_mismatch_power_mw %
          TPS_AUTONEG_POWER_STEP_MW) != 0U) ||
        ((minimum_required_power_mw /
          TPS_AUTONEG_POWER_STEP_MW) > TPS_AUTONEG_VALUE_MAX) ||
        ((capability_mismatch_power_mw /
          TPS_AUTONEG_POWER_STEP_MW) > TPS_AUTONEG_VALUE_MAX) ||
        (prefer_higher_voltage > 1U)) {
        return BADPARAM;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS,
                              TPS_REG_AUTO_NEGOTIATE_SINK,
                              data, sizeof(data));
    if (rc != OK) {
        return rc;
    }

    tps_write_bits_le(data, TPS_AUTONEG_PRIORITY_BIT, 1U,
                      (prefer_higher_voltage != 0U) ? 0U : 1U);
    tps_write_bits_le(data,
                      TPS_AUTONEG_PPS_OPTIONS_BIT,
                      TPS_AUTONEG_PPS_OPTIONS_WIDTH,
                      0U);
    tps_write_bits_le(data,
                      TPS_AUTONEG_MIN_POWER_BIT,
                      TPS_AUTONEG_VALUE_WIDTH,
                      minimum_required_power_mw /
                      TPS_AUTONEG_POWER_STEP_MW);
    tps_write_bits_le(data,
                      TPS_AUTONEG_MAX_VOLTAGE_BIT,
                      TPS_AUTONEG_VALUE_WIDTH,
                      maximum_voltage_mv /
                      TPS_AUTONEG_VOLTAGE_STEP_MV);
    tps_write_bits_le(data,
                      TPS_AUTONEG_MIN_VOLTAGE_BIT,
                      TPS_AUTONEG_VALUE_WIDTH,
                      minimum_voltage_mv /
                      TPS_AUTONEG_VOLTAGE_STEP_MV);
    tps_write_bits_le(data,
                      TPS_AUTONEG_MISMATCH_POWER_BIT,
                      TPS_AUTONEG_VALUE_WIDTH,
                      capability_mismatch_power_mw /
                      TPS_AUTONEG_POWER_STEP_MW);

    rc = tps_write_verified(TPS_REG_AUTO_NEGOTIATE_SINK,
                            data, sizeof(data));
    if (rc != OK) {
        return rc;
    }

    rc = tps_read_port_state(&port);
    if (rc != OK) {
        return rc;
    }
    if ((port.plug_present == 0U) ||
        (port.port_role != TPS_POWER_ROLE_SINK)) {
        return OK;
    }

    return tps_activate_sink_policy(command,
                                    minimum_voltage_mv,
                                    maximum_voltage_mv);
}

int tps_request_power_role(uint8_t role)
{
    static const uint8_t become_source[TPS_COMMAND_SIZE] =
        { 'S', 'W', 'S', 'r' };
    static const uint8_t become_sink[TPS_COMMAND_SIZE] =
        { 'S', 'W', 'S', 'k' };
    tps_port_state_t port;
    tps_contract_t contract;
    const uint8_t *command;
    uint8_t event;
    int rc;

    if ((role != TPS_POWER_ROLE_SOURCE) &&
        (role != TPS_POWER_ROLE_SINK)) {
        return BADPARAM;
    }

    rc = tps_read_port_state(&port);
    if (rc != OK) {
        return rc;
    }
    if (port.plug_present == 0U) {
        return BUSY;
    }
    if (port.port_role == role) {
        return OK;
    }

    if (role == TPS_POWER_ROLE_SOURCE) {
        command = become_source;
        event = TPS_NEW_CONTRACT_AS_PROVIDER;
    } else {
        command = become_sink;
        event = TPS_NEW_CONTRACT_AS_CONSUMER;
    }

    rc = tps_renegotiate(command, event, &contract);
    if (rc != OK) {
        return rc;
    }

    return (contract.role == role) ? OK : FAULT;
}

int tps_read_port_state(tps_port_state_t *port_state)
{
    uint8_t status[TPS_STATUS_SIZE];
    int rc;

    if (port_state == NULL) {
        return BADPARAM;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_STATUS,
                              status, sizeof(status));
    if (rc != OK) {
        return rc;
    }

    port_state->plug_present =
        ((status[0] & TPS_STATUS_PLUG_PRESENT) != 0U) ? 1U : 0U;
    port_state->port_role =
        ((status[0] & TPS_STATUS_PORT_ROLE_SOURCE) != 0U)
            ? TPS_POWER_ROLE_SOURCE
            : TPS_POWER_ROLE_SINK;
    port_state->vbus_status =
        (uint8_t)((status[TPS_STATUS_VBUS_BYTE] &
                   TPS_STATUS_VBUS_MASK) >>
                  TPS_STATUS_VBUS_SHIFT);
    return OK;
}

int tps_read_typec_state(uint8_t *typec_state)
{
    uint8_t data[TPS_TYPEC_STATE_SIZE];
    int rc;

    if (typec_state == NULL) {
        return BADPARAM;
    }

    rc = i2c_smbus_read_block(TPS_I2C_ADDRESS, TPS_REG_TYPEC_STATE,
                              data, sizeof(data));
    if (rc != OK) {
        return rc;
    }

    *typec_state = data[TPS_TYPEC_PORT_STATE_BYTE];
    return OK;
}

int tps_read_port_status(uint8_t *plug_present, uint8_t *power_role)
{
    tps_port_state_t port;
    int rc;

    if ((plug_present == NULL) || (power_role == NULL)) {
        return BADPARAM;
    }

    rc = tps_read_port_state(&port);
    if (rc != OK) {
        return rc;
    }

    *plug_present = port.plug_present;
    *power_role = port.plug_present
                      ? port.port_role
                      : TPS_POWER_ROLE_UNKNOWN;
    return OK;
}

int tps_read_contract(uint8_t *role,
                      uint32_t *voltage_mv,
                      uint32_t *current_ma,
                      uint32_t *power_mw)
{
    tps_contract_t contract;
    int rc;

    if ((role == NULL) || (voltage_mv == NULL) ||
        (current_ma == NULL) || (power_mw == NULL)) {
        return BADPARAM;
    }

    rc = tps_read_contract_data(&contract);
    if (rc != OK) {
        return rc;
    }

    *role = contract.role;
    *voltage_mv = contract.voltage_mv;
    *current_ma = contract.current_ma;
    *power_mw = contract.power_mw;
    return OK;
}
