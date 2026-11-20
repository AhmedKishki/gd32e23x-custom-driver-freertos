# tps25751d

Texas Instruments TPS25751D USB Type-C power-delivery controller over I2C: patch loading, source and sink policy, power role and contract reads. Built on: i2c.

## product.h

- `TPS_I2C_ADDRESS`: 8-bit I2C write address, even; required.
- `TPS_PATCH_I2C_ADDRESS_7BIT`: 7-bit I2C address the patch is written to, up to 0x7F, used by no other device on the bus; required.

## API

| Call | Does |
| --- | --- |
| `tps_apply_patch(firmware, firmware_size)` | Loads `firmware` unless the controller already runs a patch, then clears the dead-battery flag and sets a dual-role, try-source port. `BADPARAM` for a null `firmware` or a zero `firmware_size`, `FAULT` on a patch error. |
| `tps_apply_source_policy(voltage_mv, current_ma, count)` | Writes 1 to 7 fixed source offers, and renegotiates if a device is attached and the port is the source. |
| `tps_apply_sink_policy(min_mv, max_mv, min_power_mw, mismatch_power_mw, prefer_higher_voltage)` | Writes the sink auto-negotiation limits, and renegotiates if a device is attached and the port is the sink; `BUSY` if the contract ends outside the voltage window. |
| `tps_request_power_role(role)` | Swaps the port to `TPS_POWER_ROLE_SOURCE` or `TPS_POWER_ROLE_SINK`; `OK` at once if it already has it, `BUSY` with no plug. |
| `tps_read_port_state(&state)` | Reads `tps_port_state_t`: plug present, power role and VBUS status (`TPS_VBUS_STATUS_*`). |
| `tps_read_typec_state(&state)` | Reads the raw Type-C state byte (`TPS_TYPEC_STATE_*`). |
| `tps_read_port_status(&plug_present, &power_role)` | Reads plug and role; the role is `TPS_POWER_ROLE_UNKNOWN` with no plug. |
| `tps_read_contract(&role, &mv, &ma, &mw)` | Reads the active contract; `BUSY` with no plug or no contract yet. |

## Use

- You supply the patch image. Call `tps_apply_patch()` before any other call, once the controller is powered and its VIN_3V3 supply is stable.
- Source offers: `voltage_mv[0]` must be 5000, voltages strictly ascend to 20000 in 50 mV steps, currents run from 10 to 5000 mA in 10 mA steps. Sink limits: 5000 to 20000 mV in 50 mV steps with `min_mv` at most `max_mv`, powers from 0 to 255750 mW in 250 mW steps, `prefer_higher_voltage` 0 or 1. Anything else returns `BADPARAM`.
- `tps_apply_patch()` and the calls that change the port can block in `vTaskDelay` while the controller works. Call them from a task, and use one task for the controller.
- Failures are the I2C codes plus `BUSY` (command timeout, no plug, no contract yet) and `FAULT` (rejected command, readback mismatch, unsupported contract).
