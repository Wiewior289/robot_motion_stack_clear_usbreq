#include "robot_control_dispatcher.h"

#include <string.h>

static uint8_t command_is_newer(uint32_t candidate, uint32_t previous)
{
    uint32_t delta = candidate - previous;
    return ((delta != 0U) && (delta < 0x80000000UL)) ? 1U : 0U;
}

static uint8_t command_is_motion_preset(uint8_t command_code)
{
    return ((command_code >= ROBOT_CONTROL_INTERNAL_PRESET_FORWARD) &&
            (command_code <= ROBOT_CONTROL_INTERNAL_PRESET_TURN_RIGHT)) ? 1U : 0U;
}

static uint8_t command_equal(const RobotControlMotionCommand *a,
                             const RobotControlMotionCommand *b)
{
    if ((a == NULL) || (b == NULL))
        return 0U;

    /* MESSAGE_ID may differ on an application-level replay of COMMAND_ID. */
    return ((a->command_id == b->command_id) &&
            (a->command_code == b->command_code) &&
            (a->command_flags == b->command_flags) &&
            (a->valid_for_ms == b->valid_for_ms) &&
            (a->linear_velocity_mm_s == b->linear_velocity_mm_s) &&
            (a->angular_velocity_mrad_s == b->angular_velocity_mrad_s)) ? 1U : 0U;
}

static void clear_command_slots(RobotControlDispatcher *dispatcher)
{
    (void)memset(&dispatcher->stop_slot, 0, sizeof(dispatcher->stop_slot));
    (void)memset(&dispatcher->set_motion_slot, 0,
                 sizeof(dispatcher->set_motion_slot));
}

void RobotControlDispatcher_Init(RobotControlDispatcher *dispatcher)
{
    if (dispatcher == NULL)
        return;

    (void)memset(dispatcher, 0, sizeof(*dispatcher));
}

void RobotControlDispatcher_ResetSession(RobotControlDispatcher *dispatcher,
                                         uint32_t session_id)
{
    uint8_t controller_ready;

    if (dispatcher == NULL)
        return;

    controller_ready = dispatcher->motion_controller_ready;
    if ((dispatcher->session_valid != 0U) &&
        (dispatcher->session_id != session_id))
        dispatcher->session_change_pending = 1U;
    clear_command_slots(dispatcher);
    dispatcher->session_id = session_id;
    dispatcher->session_valid = 1U;
    dispatcher->last_heartbeat_counter = 0U;
    dispatcher->last_heartbeat_us = 0U;
    dispatcher->heartbeat_seen = 0U;
    dispatcher->last_command_id = 0U;
    (void)memset(&dispatcher->last_command, 0,
                 sizeof(dispatcher->last_command));
    dispatcher->last_command_result = ROBOT_CONTROL_COMMAND_RESULT_NONE;
    dispatcher->last_command_valid = 0U;
    dispatcher->command_lease_start_us = 0U;
    dispatcher->command_lease_duration_us = 0U;
    dispatcher->command_lease_active = 0U;
    /* A new session must not inherit permission to enqueue motion. */
    dispatcher->motion_controller_ready =
        (dispatcher->session_change_pending != 0U) ? 0U : controller_ready;
}


uint8_t RobotControlDispatcher_TakeSessionChange(
    RobotControlDispatcher *dispatcher)
{
    uint8_t pending;
    if (dispatcher == NULL) return 0U;
    pending = dispatcher->session_change_pending;
    dispatcher->session_change_pending = 0U;
    return pending;
}

void RobotControlDispatcher_SetMotionStatus(
    RobotControlDispatcher *dispatcher,
    uint8_t motion_state,
    uint32_t active_command_id,
    uint32_t fault_flags)
{
    if (dispatcher == NULL)
        return;

    dispatcher->motion_state = motion_state;
    dispatcher->active_command_id = active_command_id;
    dispatcher->motion_fault_flags = fault_flags;
}

void RobotControlDispatcher_SetMotionControllerReady(
    RobotControlDispatcher *dispatcher, uint8_t ready)
{
    if (dispatcher == NULL)
        return;

    dispatcher->motion_controller_ready = (ready != 0U) ? 1U : 0U;
    if (dispatcher->motion_controller_ready == 0U)
    {
        clear_command_slots(dispatcher);
        dispatcher->command_lease_active = 0U;
        dispatcher->command_lease_duration_us = 0U;
    }
}

uint8_t RobotControlDispatcher_IsLinkWatchdogExpired(
    const RobotControlDispatcher *dispatcher,
    uint32_t now_us,
    uint32_t timeout_us)
{
    if ((dispatcher == NULL) || (timeout_us == 0U))
        return 0U;
    if (dispatcher->heartbeat_seen == 0U)
        return 1U;

    /* Unsigned subtraction is wrap-safe for timeouts below 2^31 microseconds. */
    return ((uint32_t)(now_us - dispatcher->last_heartbeat_us) >= timeout_us) ?
           1U : 0U;
}

uint8_t RobotControlDispatcher_IsCommandLeaseExpired(
    const RobotControlDispatcher *dispatcher,
    uint32_t now_us)
{
    if ((dispatcher == NULL) || (dispatcher->command_lease_active == 0U))
        return 0U;

    return ((uint32_t)(now_us - dispatcher->command_lease_start_us) >=
            dispatcher->command_lease_duration_us) ? 1U : 0U;
}

uint8_t RobotControlDispatcher_TakeNextCommand(
    RobotControlDispatcher *dispatcher,
    RobotControlQueuedCommand *out_command)
{
    if ((dispatcher == NULL) || (out_command == NULL))
        return 0U;

    if (dispatcher->stop_slot.valid != 0U)
    {
        *out_command = dispatcher->stop_slot;
        (void)memset(&dispatcher->stop_slot, 0,
                     sizeof(dispatcher->stop_slot));
        /* Lease remains active until the controller actually takes STOP. */
        dispatcher->command_lease_active = 0U;
        dispatcher->command_lease_duration_us = 0U;
        return 1U;
    }

    if (dispatcher->set_motion_slot.valid != 0U)
    {
        *out_command = dispatcher->set_motion_slot;
        (void)memset(&dispatcher->set_motion_slot, 0,
                     sizeof(dispatcher->set_motion_slot));
        return 1U;
    }

    return 0U;
}

static RobotMotionStatus encode_status(const RobotControlDispatcher *dispatcher,
                                       uint32_t response_message_id,
                                       uint32_t request_message_id,
                                       uint32_t command_id,
                                       uint8_t command_result,
                                       uint8_t *out_payload,
                                       size_t out_capacity,
                                       size_t *out_length)
{
    RobotControlMotionStatus status;

    (void)memset(&status, 0, sizeof(status));
    status.message_id = response_message_id;
    status.in_reply_to_message_id = request_message_id;
    status.command_id = command_id;
    status.command_result = command_result;
    status.motion_state = (dispatcher != NULL) ?
        dispatcher->motion_state : ROBOT_CONTROL_STATE_SAFE_STANDBY;
    if (dispatcher != NULL)
    {
        status.active_command_id = dispatcher->active_command_id;
        status.fault_flags = dispatcher->motion_fault_flags;
    }

    return RobotControlLinkV1_EncodeMotionStatus(
        &status, out_payload, out_capacity, out_length);
}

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
    uint8_t *handled)
{
    RobotMotionStatus decode_status;

    if ((dispatcher == NULL) || (payload == NULL) ||
        (out_payload == NULL) || (out_length == NULL) || (handled == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;

    *handled = 0U;
    *out_length = 0U;

    if (payload_len < 2U)
        return ROBOT_MOTION_STATUS_OK;

    if ((payload[1] != ROBOT_CONTROL_TYPE_HEARTBEAT) &&
        (payload[1] != ROBOT_CONTROL_TYPE_MOTION_COMMAND) &&
        (payload[1] != ROBOT_CONTROL_TYPE_DRIVE_PRESET))
        return ROBOT_MOTION_STATUS_OK;

    *handled = 1U;

    if ((dispatcher->session_valid == 0U) ||
        (dispatcher->session_id != session_id))
    {
        RobotControlDispatcher_ResetSession(dispatcher, session_id);
    }

    if (payload[1] == ROBOT_CONTROL_TYPE_HEARTBEAT)
    {
        RobotControlHeartbeat heartbeat;

        decode_status = RobotControlLinkV1_DecodeHeartbeat(
            payload, payload_len, &heartbeat);
        if (decode_status != ROBOT_MOTION_STATUS_OK)
            return decode_status;

        /*
         * Counter progression is checked within one CZAR session. A duplicate
         * or stale counter still receives a status response but cannot refresh
         * the link watchdog timestamp.
         */
        if ((dispatcher->heartbeat_seen == 0U) ||
            (command_is_newer(heartbeat.heartbeat_counter,
                              dispatcher->last_heartbeat_counter) != 0U))
        {
            dispatcher->last_heartbeat_counter = heartbeat.heartbeat_counter;
            dispatcher->last_heartbeat_us = now_us;
            dispatcher->heartbeat_seen = 1U;
        }

        return encode_status(dispatcher, response_message_id, heartbeat.message_id, 0U,
                             ROBOT_CONTROL_COMMAND_RESULT_NONE,
                             out_payload, out_capacity, out_length);
    }

    {
        RobotControlMotionCommand command;
        uint8_t command_result = ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE;

        if (payload[1] == ROBOT_CONTROL_TYPE_DRIVE_PRESET)
        {
            RobotControlDrivePreset preset;

            decode_status = RobotControlLinkV1_DecodeDrivePreset(
                payload, payload_len, &preset);
            if (decode_status != ROBOT_MOTION_STATUS_OK)
                return decode_status;

            (void)memset(&command, 0, sizeof(command));
            command.message_id = preset.message_id;
            command.command_id = preset.command_id;
            command.valid_for_ms = preset.valid_for_ms;
            switch (preset.preset_id)
            {
                case ROBOT_CONTROL_DRIVE_PRESET_FORWARD:
                    command.command_code = ROBOT_CONTROL_INTERNAL_PRESET_FORWARD;
                    break;
                case ROBOT_CONTROL_DRIVE_PRESET_BACKWARD:
                    command.command_code = ROBOT_CONTROL_INTERNAL_PRESET_BACKWARD;
                    break;
                case ROBOT_CONTROL_DRIVE_PRESET_TURN_LEFT:
                    command.command_code = ROBOT_CONTROL_INTERNAL_PRESET_TURN_LEFT;
                    break;
                case ROBOT_CONTROL_DRIVE_PRESET_TURN_RIGHT:
                    command.command_code = ROBOT_CONTROL_INTERNAL_PRESET_TURN_RIGHT;
                    break;
                default:
                    return ROBOT_MOTION_STATUS_BAD_RECORD;
            }
        }
        else
        {
            decode_status = RobotControlLinkV1_DecodeMotionCommand(
                payload, payload_len, &command);
            if (decode_status != ROBOT_MOTION_STATUS_OK)
                return decode_status;
        }
        if (command.command_id == 0U)
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        if (dispatcher->last_command_valid != 0U)
        {
            if (command.command_id == dispatcher->last_command_id)
            {
                if (command_equal(&command, &dispatcher->last_command) != 0U)
                {
                    command_result = dispatcher->last_command_result;
                }
                else
                {
                    command_result = ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE;
                }

                return encode_status(dispatcher, response_message_id, command.message_id,
                                     command.command_id, command_result,
                                     out_payload, out_capacity, out_length);
            }

            if (command_is_newer(command.command_id,
                                 dispatcher->last_command_id) == 0U)
            {
                return encode_status(dispatcher, response_message_id, command.message_id,
                                     command.command_id,
                                     ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE,
                                     out_payload, out_capacity, out_length);
            }
        }

        /*
         * STOP is a local safety request, not a motion-enable request.
         * Accept and queue it even while the controller is DISARMED/not ready.
         * The controller must consume P0 independently of feedback readiness;
         * SET_MOTION remains gated by the readiness predicate.
         */
        if (command.command_code == ROBOT_CONTROL_COMMAND_STOP)
        {
            dispatcher->stop_slot.command = command;
            dispatcher->stop_slot.session_id = session_id;
            dispatcher->stop_slot.accepted_at_us = now_us;
            dispatcher->stop_slot.valid = 1U;
            (void)memset(&dispatcher->set_motion_slot, 0,
                         sizeof(dispatcher->set_motion_slot));
            dispatcher->command_lease_active = 0U;
            dispatcher->command_lease_duration_us = 0U;
            command_result = ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED;
        }
        else if ((dispatcher->motion_controller_ready != 0U) &&
                 ((command.command_code == ROBOT_CONTROL_COMMAND_SET_MOTION) ||
                  (command_is_motion_preset(command.command_code) != 0U)))
        {
            if (dispatcher->stop_slot.valid == 0U)
            {
                dispatcher->set_motion_slot.command = command;
                dispatcher->set_motion_slot.session_id = session_id;
                dispatcher->set_motion_slot.accepted_at_us = now_us;
                dispatcher->set_motion_slot.valid = 1U;
                dispatcher->command_lease_start_us = now_us;
                dispatcher->command_lease_duration_us =
                    (uint32_t)command.valid_for_ms * 1000U;
                dispatcher->command_lease_active = 1U;
                command_result = ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED;
            }
        }

        dispatcher->last_command_id = command.command_id;
        dispatcher->last_command = command;
        dispatcher->last_command_result = command_result;
        dispatcher->last_command_valid = 1U;

        return encode_status(dispatcher, response_message_id, command.message_id,
                             command.command_id, command_result,
                             out_payload, out_capacity, out_length);
    }
}
