#include "robot_control_dispatcher.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t encode_heartbeat(uint8_t *out, uint32_t message_id,
                               uint32_t counter)
{
    RobotControlHeartbeat heartbeat;
    size_t length = 0U;

    (void)memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = message_id;
    heartbeat.heartbeat_counter = counter;
    assert(RobotControlLinkV1_EncodeHeartbeat(
        &heartbeat, out, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static size_t encode_command(uint8_t *out, uint32_t message_id,
                             uint32_t command_id, uint8_t code,
                             int32_t linear, int32_t angular,
                             uint16_t valid_for_ms)
{
    RobotControlMotionCommand command;
    size_t length = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.message_id = message_id;
    command.command_id = command_id;
    command.command_code = code;
    command.linear_velocity_mm_s = linear;
    command.angular_velocity_mrad_s = angular;
    command.valid_for_ms = valid_for_ms;
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &command, out, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static size_t encode_drive_preset(uint8_t *out, uint32_t message_id,
                                  uint32_t command_id, uint8_t preset_id,
                                  uint16_t valid_for_ms)
{
    RobotControlDrivePreset preset;
    size_t length = 0U;
    (void)memset(&preset, 0, sizeof(preset));
    preset.message_id = message_id;
    preset.command_id = command_id;
    preset.preset_id = preset_id;
    preset.valid_for_ms = valid_for_ms;
    assert(RobotControlLinkV1_EncodeDrivePreset(
        &preset, out, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static RobotControlMotionStatus dispatch(
    RobotControlDispatcher *dispatcher,
    uint32_t session_id,
    uint32_t now_us,
    const uint8_t *payload,
    size_t payload_len,
    uint32_t response_message_id)
{
    uint8_t response[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t response_len = 0U;
    uint8_t handled = 0U;
    RobotControlMotionStatus status;

    assert(RobotControlDispatcher_Process(
        dispatcher, session_id, now_us, payload, payload_len,
        response_message_id, response, sizeof(response), &response_len,
        &handled) == ROBOT_MOTION_STATUS_OK);
    assert(handled == 1U);
    assert(RobotControlLinkV1_DecodeMotionStatus(
        response, response_len, &status) == ROBOT_MOTION_STATUS_OK);
    assert(status.in_reply_to_message_id != 0U);
    return status;
}

static void test_heartbeat_watchdog_and_session_reset(void)
{
    RobotControlDispatcher dispatcher;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;
    RobotControlMotionStatus status;

    RobotControlDispatcher_Init(&dispatcher);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 100U, 100U) == 1U);

    length = encode_heartbeat(payload, 1U, 10U);
    status = dispatch(&dispatcher, 0x1111U, 100U, payload, length, 2U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_NONE);
    assert(status.command_id == 0U);
    assert(dispatcher.heartbeat_seen == 1U);
    assert(dispatcher.last_heartbeat_counter == 10U);
    assert(dispatcher.last_heartbeat_us == 100U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 199U, 100U) == 0U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 200U, 100U) == 1U);

    /* A duplicate counter gets a response but cannot refresh the watchdog. */
    length = encode_heartbeat(payload, 3U, 10U);
    status = dispatch(&dispatcher, 0x1111U, 150U, payload, length, 4U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_NONE);
    assert(dispatcher.last_heartbeat_us == 100U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 200U, 100U) == 1U);

    /* Counter progression and the microsecond clock both wrap safely. */
    RobotControlDispatcher_ResetSession(&dispatcher, 0x2222U);
    length = encode_heartbeat(payload, 5U, 0xFFFFFFFEUL);
    (void)dispatch(&dispatcher, 0x2222U, 0xFFFFFFF0UL,
                   payload, length, 6U);
    length = encode_heartbeat(payload, 7U, 1U);
    (void)dispatch(&dispatcher, 0x2222U, 0x00000020UL,
                   payload, length, 8U);
    assert(dispatcher.last_heartbeat_counter == 1U);
    assert(dispatcher.last_heartbeat_us == 0x20U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 0x60U, 0x40U) == 1U);

    /* A new CZAR session resets heartbeat and replay state. */
    RobotControlDispatcher_ResetSession(&dispatcher, 0x3333U);
    assert(dispatcher.heartbeat_seen == 0U);
    assert(dispatcher.last_command_valid == 0U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 0x70U, 1U) == 1U);
}

static void test_command_queue_priority_latest_wins_and_lease(void)
{
    RobotControlDispatcher dispatcher;
    RobotControlQueuedCommand queued;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;
    RobotControlMotionStatus status;

    RobotControlDispatcher_Init(&dispatcher);
    RobotControlDispatcher_SetMotionControllerReady(&dispatcher, 1U);

    length = encode_command(payload, 10U, 1U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            120, 25, 100U);
    status = dispatch(&dispatcher, 0xA1U, 100U, payload, length, 11U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.set_motion_slot.valid == 1U);
    assert(RobotControlDispatcher_IsCommandLeaseExpired(
        &dispatcher, 100099U) == 0U);
    assert(RobotControlDispatcher_IsCommandLeaseExpired(
        &dispatcher, 100100U) == 1U);

    /* HEARTBEAT refreshes link liveness, never the motion lease. */
    length = encode_heartbeat(payload, 12U, 1U);
    (void)dispatch(&dispatcher, 0xA1U, 500U, payload, length, 13U);
    assert(dispatcher.command_lease_start_us == 100U);
    assert(RobotControlDispatcher_IsCommandLeaseExpired(
        &dispatcher, 100100U) == 1U);

    /* A newer pending SET_MOTION replaces the older pending intent. */
    length = encode_command(payload, 14U, 2U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            200, -10, 250U);
    status = dispatch(&dispatcher, 0xA1U, 600U, payload, length, 15U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    length = encode_command(payload, 16U, 3U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            300, 15, 500U);
    status = dispatch(&dispatcher, 0xA1U, 700U, payload, length, 17U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.set_motion_slot.command.command_id == 3U);

    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 1U);
    assert(queued.command.command_id == 3U);
    assert(queued.command.linear_velocity_mm_s == 300);
    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 0U);

    /* STOP preempts the pending SET_MOTION slot. */
    length = encode_command(payload, 18U, 4U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            400, 0, 1000U);
    status = dispatch(&dispatcher, 0xA1U, 800U, payload, length, 19U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);

    length = encode_command(payload, 20U, 5U,
                            ROBOT_CONTROL_COMMAND_STOP,
                            0, 0, 0U);
    status = dispatch(&dispatcher, 0xA1U, 900U, payload, length, 21U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.stop_slot.valid == 1U);
    assert(dispatcher.set_motion_slot.valid == 0U);
    assert(RobotControlDispatcher_IsCommandLeaseExpired(
        &dispatcher, 900U) == 0U);

    /* A SET_MOTION cannot pass a pending P0 STOP. */
    length = encode_command(payload, 22U, 6U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            100, 0, 100U);
    status = dispatch(&dispatcher, 0xA1U, 950U, payload, length, 23U);
    assert(status.command_result ==
           ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE);

    /* Duplicate COMMAND_ID returns its cached result and is never requeued. */
    length = encode_command(payload, 24U, 6U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            100, 0, 100U);
    status = dispatch(&dispatcher, 0xA1U, 960U, payload, length, 25U);
    assert(status.command_result ==
           ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE);

    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 1U);
    assert(queued.command.command_id == 5U);
    assert(queued.command.command_code == ROBOT_CONTROL_COMMAND_STOP);
    assert(dispatcher.command_lease_active == 0U);
    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 0U);
}

static void test_drive_preset_enters_bounded_motion_slot(void)
{
    RobotControlDispatcher dispatcher;
    RobotControlQueuedCommand queued;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;
    RobotControlMotionStatus status;

    RobotControlDispatcher_Init(&dispatcher);
    RobotControlDispatcher_SetMotionControllerReady(&dispatcher, 1U);

    length = encode_drive_preset(payload, 1U, 1U,
                                 ROBOT_CONTROL_DRIVE_PRESET_FORWARD, 400U);
    status = dispatch(&dispatcher, 0xD1U, 100U, payload, length, 2U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.command_lease_active == 1U);
    assert(dispatcher.command_lease_duration_us == 400000U);

    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 1U);
    assert(queued.command.command_code ==
           ROBOT_CONTROL_INTERNAL_PRESET_FORWARD);
    assert(queued.command.valid_for_ms == 400U);
    assert(queued.command.linear_velocity_mm_s == 0);
    assert(queued.command.angular_velocity_mrad_s == 0);
}

static void test_motion_status_snapshot(void)
{
    RobotControlDispatcher dispatcher;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;
    RobotControlMotionStatus status;

    RobotControlDispatcher_Init(&dispatcher);
    RobotControlDispatcher_SetMotionStatus(
        &dispatcher, ROBOT_CONTROL_STATE_STOPPING, 0x12345678U, 0x00000020U);

    length = encode_heartbeat(payload, 1U, 1U);
    status = dispatch(&dispatcher, 0xABU, 100U, payload, length, 2U);
    assert(status.motion_state == ROBOT_CONTROL_STATE_STOPPING);
    assert(status.active_command_id == 0x12345678U);
    assert(status.fault_flags == 0x00000020U);
}

static void test_stop_idempotency_and_controller_gate(void)
{
    RobotControlDispatcher dispatcher;
    RobotControlQueuedCommand queued;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;
    RobotControlMotionStatus status;

    RobotControlDispatcher_Init(&dispatcher);

    /*
     * P0 STOP is accepted even while motion readiness is false. This is the
     * critical distinction: stopping must not depend on permission to move.
     */
    length = encode_command(payload, 30U, 1U,
                            ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    status = dispatch(&dispatcher, 0xB1U, 100U, payload, length, 31U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.stop_slot.valid == 1U);
    assert(dispatcher.set_motion_slot.valid == 0U);
    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 1U);
    assert(queued.command.command_id == 1U);
    assert(queued.command.command_code == ROBOT_CONTROL_COMMAND_STOP);

    /* SET_MOTION remains rejected until the controller is ready. */
    length = encode_command(payload, 32U, 2U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION, 100, 0, 100U);
    status = dispatch(&dispatcher, 0xB1U, 150U, payload, length, 33U);
    assert(status.command_result ==
           ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE);

    RobotControlDispatcher_SetMotionControllerReady(&dispatcher, 1U);
    length = encode_command(payload, 34U, 3U,
                            ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    status = dispatch(&dispatcher, 0xB1U, 200U, payload, length, 35U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);

    /* Same COMMAND_ID with a new MESSAGE_ID is an application replay. */
    length = encode_command(payload, 36U, 3U,
                            ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    status = dispatch(&dispatcher, 0xB1U, 210U, payload, length, 37U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.stop_slot.command.message_id == 34U);

    /* Same ID with different command data is not allowed to mutate the slot. */
    length = encode_command(payload, 38U, 3U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION, 100, 0, 100U);
    status = dispatch(&dispatcher, 0xB1U, 220U, payload, length, 39U);
    assert(status.command_result ==
           ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE);
    assert(dispatcher.stop_slot.command.command_code ==
           ROBOT_CONTROL_COMMAND_STOP);

    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 1U);
    assert(queued.command.command_id == 3U);

    /* Disabling the controller clears queued work and the command lease. */
    length = encode_command(payload, 40U, 4U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            100, 0, 100U);
    status = dispatch(&dispatcher, 0xB1U, 300U, payload, length, 41U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    RobotControlDispatcher_SetMotionControllerReady(&dispatcher, 0U);
    assert(dispatcher.set_motion_slot.valid == 0U);
    assert(dispatcher.command_lease_active == 0U);
}


static void test_session_reset_invalidates_readiness_and_latches_stop_event(void)
{
    RobotControlDispatcher dispatcher;
    RobotControlQueuedCommand queued;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;
    RobotControlMotionStatus status;

    RobotControlDispatcher_Init(&dispatcher);
    RobotControlDispatcher_SetMotionControllerReady(&dispatcher, 1U);

    length = encode_heartbeat(payload, 100U, 1U);
    (void)dispatch(&dispatcher, 0x5101U, 1000U, payload, length, 101U);

    length = encode_command(payload, 102U, 1U,
                            ROBOT_CONTROL_COMMAND_SET_MOTION,
                            80, 0, 500U);
    status = dispatch(&dispatcher, 0x5101U, 1100U, payload, length, 103U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.set_motion_slot.valid == 1U);

    length = encode_command(payload, 104U, 2U,
                            ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    status = dispatch(&dispatcher, 0x5101U, 1200U, payload, length, 105U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(dispatcher.stop_slot.valid == 1U);
    assert(dispatcher.set_motion_slot.valid == 0U);

    /* A session reset clears stale slots and revokes readiness until local stop. */
    RobotControlDispatcher_ResetSession(&dispatcher, 0x5102U);
    assert(dispatcher.motion_controller_ready == 0U);
    assert(dispatcher.session_change_pending == 1U);
    assert(RobotControlDispatcher_TakeSessionChange(&dispatcher) == 1U);
    assert(RobotControlDispatcher_TakeSessionChange(&dispatcher) == 0U);
    assert(dispatcher.stop_slot.valid == 0U);
    assert(dispatcher.set_motion_slot.valid == 0U);
    assert(dispatcher.command_lease_active == 0U);
    assert(dispatcher.last_command_valid == 0U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 1300U, 100U) == 1U);
    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 0U);

    /* First heartbeat in the new session restores link liveness. */
    length = encode_heartbeat(payload, 106U, 1U);
    status = dispatch(&dispatcher, 0x5102U, 1400U, payload, length, 107U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_NONE);
    assert(dispatcher.heartbeat_seen == 1U);
    assert(dispatcher.motion_controller_ready == 0U);
    assert(dispatcher.command_lease_active == 0U);
    assert(RobotControlDispatcher_IsLinkWatchdogExpired(
        &dispatcher, 1401U, 100U) == 0U);
    assert(RobotControlDispatcher_TakeNextCommand(
        &dispatcher, &queued) == 0U);
}

int main(void)
{
    test_heartbeat_watchdog_and_session_reset();
    test_command_queue_priority_latest_wins_and_lease();
    test_drive_preset_enters_bounded_motion_slot();
    test_motion_status_snapshot();
    test_stop_idempotency_and_controller_gate();
    test_session_reset_invalidates_readiness_and_latches_stop_event();
    puts("ROBOT CONTROL dispatcher tests: PASS");
    return 0;
}
