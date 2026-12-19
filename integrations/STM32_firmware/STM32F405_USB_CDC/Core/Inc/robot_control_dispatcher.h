#ifndef ROBOT_CONTROL_DISPATCHER_H
#define ROBOT_CONTROL_DISPATCHER_H

#include <stddef.h>
#include <stdint.h>
#include "robot_control_link_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Application-level control routing and bounded command handoff.
 *
 * The dispatcher never touches USB, PWM, GPIO, ADC, encoder timers or HAL.
 * Motion execution remains disabled until a real Motion Controller explicitly
 * marks itself ready.
 */
typedef struct
{
    RobotControlMotionCommand command;
    uint32_t session_id;
    uint32_t accepted_at_us;
    uint8_t valid;
} RobotControlQueuedCommand;

typedef struct
{
    uint32_t session_id;
    uint8_t session_valid;
    uint8_t session_change_pending;

    uint32_t last_heartbeat_counter;
    uint32_t last_heartbeat_us;
    uint8_t heartbeat_seen;

    uint8_t motion_controller_ready;
    uint8_t motion_state;
    uint32_t active_command_id;
    uint32_t motion_fault_flags;
    RobotControlQueuedCommand stop_slot;
    RobotControlQueuedCommand set_motion_slot;

    uint32_t last_command_id;
    RobotControlMotionCommand last_command;
    uint8_t last_command_result;
    uint8_t last_command_valid;

    uint32_t command_lease_start_us;
    uint32_t command_lease_duration_us;
    uint8_t command_lease_active;
} RobotControlDispatcher;

void RobotControlDispatcher_Init(RobotControlDispatcher *dispatcher);
void RobotControlDispatcher_ResetSession(RobotControlDispatcher *dispatcher,
                                         uint32_t session_id);
uint8_t RobotControlDispatcher_TakeSessionChange(
    RobotControlDispatcher *dispatcher);

void RobotControlDispatcher_SetMotionControllerReady(
    RobotControlDispatcher *dispatcher, uint8_t ready);
void RobotControlDispatcher_SetMotionStatus(
    RobotControlDispatcher *dispatcher,
    uint8_t motion_state,
    uint32_t active_command_id,
    uint32_t fault_flags);

/*
 * Returns 1 when the configured timeout has elapsed or no valid heartbeat
 * has been observed. timeout_us == 0 disables the watchdog check.
 * This function does not execute a stop; the Motion Controller must own that.
 */
uint8_t RobotControlDispatcher_IsLinkWatchdogExpired(
    const RobotControlDispatcher *dispatcher,
    uint32_t now_us,
    uint32_t timeout_us);

/* Heartbeat never refreshes this lease. Only an accepted SET_MOTION does.
 * The controller must check expiry before applying a dequeued SET_MOTION. */
uint8_t RobotControlDispatcher_IsCommandLeaseExpired(
    const RobotControlDispatcher *dispatcher,
    uint32_t now_us);

/* P0 STOP is returned before P1 SET_MOTION. No blocking or allocation. */
uint8_t RobotControlDispatcher_TakeNextCommand(
    RobotControlDispatcher *dispatcher,
    RobotControlQueuedCommand *out_command);

/*
 * Dispatches HEARTBEAT, MOTION_COMMAND and DRIVE_PRESET application payloads.
 * handled is set to 1 for a recognized type, including malformed payloads.
 * Unsupported application types leave handled at 0.
 */
RobotMotionStatus RobotControlDispatcher_Process(
    RobotControlDispatcher *dispatcher,
    uint32_t session_id,
    uint32_t now_us,
    const uint8_t *payload,
    size_t payload_len,
    uint32_t response_message_id,
    uint8_t *out_payload,
    size_t out_capacity,
    size_t *out_length,
    uint8_t *handled);

#ifdef __cplusplus
}
#endif

#endif
