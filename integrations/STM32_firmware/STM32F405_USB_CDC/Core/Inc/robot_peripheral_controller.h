#ifndef ROBOT_PERIPHERAL_CONTROLLER_H
#define ROBOT_PERIPHERAL_CONTROLLER_H

#include <stdint.h>
#include "robot_control_link_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_PERIPHERAL_ACTUATOR_COUNT 3U

typedef enum
{
    ROBOT_PERIPHERAL_OK = 0U,
    ROBOT_PERIPHERAL_BAD_ARGUMENT,
    ROBOT_PERIPHERAL_BAD_STATE,
    ROBOT_PERIPHERAL_BAD_RANGE,
    ROBOT_PERIPHERAL_STALE_COMMAND,
    ROBOT_PERIPHERAL_INTERLOCK,
    ROBOT_PERIPHERAL_IO_ERROR
} RobotPeripheralResult;

/*
 * Adapter callbacks must be bounded and non-blocking.
 * read_output reports the MCU/driver output state, not motor rotation.
 */
typedef struct
{
    uint8_t (*is_available)(void *context, uint8_t actuator_id);
    uint8_t (*interlocks_ok)(void *context, uint8_t actuator_id);
    RobotPeripheralResult (*set_output)(void *context,
                                         uint8_t actuator_id,
                                         uint8_t state);
    uint8_t (*read_output)(void *context,
                           uint8_t actuator_id,
                           uint8_t *out_state);
} RobotPeripheralOps;

typedef struct
{
    uint32_t max_lease_us;
    uint8_t initialized;
    uint8_t available[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint8_t output_state[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint8_t last_command_valid[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint8_t last_command_state[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint16_t last_command_lease_ms[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint8_t last_command_result[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint32_t last_command_id[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint32_t lease_start_us[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint32_t lease_duration_us[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint32_t fault_flags;
    const RobotPeripheralOps *ops;
    void *ops_context;
} RobotPeripheralController;

uint8_t RobotPeripheralController_Init(
    RobotPeripheralController *controller,
    const RobotPeripheralOps *ops,
    void *ops_context,
    uint32_t max_lease_us);

/* New CZAR session: force available outputs OFF and clear command replay state. */
void RobotPeripheralController_ResetSession(RobotPeripheralController *controller);

/* Per-actuator COMMAND_ID is monotonic. Duplicate requests never renew leases. */
RobotPeripheralResult RobotPeripheralController_Process(
    RobotPeripheralController *controller,
    const RobotControlPeripheralCommand *command,
    uint32_t now_us,
    uint8_t link_alive,
    RobotControlPeripheralStatus *out_status);

/* Link loss, lease expiry or interlock loss locally requests OFF. */
void RobotPeripheralController_Step(
    RobotPeripheralController *controller,
    uint32_t now_us,
    uint8_t link_alive);

uint8_t RobotPeripheralController_GetOutputState(
    const RobotPeripheralController *controller,
    uint8_t actuator_id);

uint32_t RobotPeripheralController_GetFaultFlags(
    const RobotPeripheralController *controller);

#ifdef __cplusplus
}
#endif

#endif
