#include "robot_motion_controller.h"
#include "robot_control_link_v1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    uint16_t code[8];
    uint32_t command_id[8];
    int32_t arg0[8];
    int32_t arg1[8];
    uint32_t arg2[8];
    uint32_t arg3[8];
    uint8_t flags[8];
    uint8_t count;
} DiagnosticCapture;

static void capture_diagnostic(
    void *context, uint32_t timestamp_us, uint16_t event_code,
    uint8_t event_flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3)
{
    DiagnosticCapture *capture = (DiagnosticCapture *)context;
    uint8_t i = capture->count;
    (void)timestamp_us;
    if (i >= 8U) return;
    capture->code[i] = event_code;
    capture->flags[i] = event_flags;
    capture->command_id[i] = command_id;
    capture->arg0[i] = arg0;
    capture->arg1[i] = arg1;
    capture->arg2[i] = arg2;
    capture->arg3[i] = arg3;
    capture->count++;
}

typedef struct
{
    RobotMotionPlatformFeedback feedback;
    int32_t applied_linear;
    int32_t applied_angular;
    uint32_t apply_count;
    uint32_t stop_count;
    uint8_t fail_apply;
    uint8_t fail_stop;
} FakePlatform;

static RobotMotionPlatformResult fake_read(
    void *context, RobotMotionPlatformFeedback *out)
{
    FakePlatform *fake = (FakePlatform *)context;
    *out = fake->feedback;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult fake_apply(
    void *context, int32_t linear, int32_t angular)
{
    FakePlatform *fake = (FakePlatform *)context;
    if (fake->fail_apply != 0U)
        return ROBOT_MOTION_PLATFORM_ERROR;
    fake->applied_linear = linear;
    fake->applied_angular = angular;
    fake->apply_count++;
    fake->feedback.stopped = 0U;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult fake_stop(void *context)
{
    FakePlatform *fake = (FakePlatform *)context;
    if (fake->fail_stop != 0U)
        return ROBOT_MOTION_PLATFORM_ERROR;
    fake->stop_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}

static const RobotMotionPlatformOps fake_ops = {
    fake_read, fake_apply, fake_stop
};

static size_t make_heartbeat(uint8_t *payload, uint32_t message_id,
                             uint32_t counter)
{
    RobotControlHeartbeat heartbeat;
    size_t length = 0U;
    memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = message_id;
    heartbeat.heartbeat_counter = counter;
    assert(RobotControlLinkV1_EncodeHeartbeat(
        &heartbeat, payload, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static size_t make_command(uint8_t *payload, uint32_t message_id,
                           uint32_t command_id, uint8_t code,
                           int32_t linear, int32_t angular,
                           uint16_t valid_for_ms)
{
    RobotControlMotionCommand command;
    size_t length = 0U;
    memset(&command, 0, sizeof(command));
    command.message_id = message_id;
    command.command_id = command_id;
    command.command_code = code;
    command.linear_velocity_mm_s = linear;
    command.angular_velocity_mrad_s = angular;
    command.valid_for_ms = valid_for_ms;
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &command, payload, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static size_t make_drive_preset(uint8_t *payload, uint32_t message_id,
                                uint32_t command_id, uint8_t preset_id,
                                uint16_t valid_for_ms)
{
    RobotControlDrivePreset preset;
    size_t length = 0U;
    memset(&preset, 0, sizeof(preset));
    preset.message_id = message_id;
    preset.command_id = command_id;
    preset.preset_id = preset_id;
    preset.valid_for_ms = valid_for_ms;
    assert(RobotControlLinkV1_EncodeDrivePreset(
        &preset, payload, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static void feed(RobotControlDispatcher *dispatcher, uint32_t session,
                 uint32_t now, const uint8_t *payload, size_t length)
{
    uint8_t response[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t response_length = 0U;
    uint8_t handled = 0U;
    assert(RobotControlDispatcher_Process(
        dispatcher, session, now, payload, length, 99U,
        response, sizeof(response), &response_length, &handled) ==
        ROBOT_MOTION_STATUS_OK);
    assert(handled == 1U);
    assert(response_length > 0U);
}

static void setup(RobotMotionController *controller,
                  RobotControlDispatcher *dispatcher,
                  FakePlatform *fake)
{
    RobotMotionControllerConfig config = {
        500000U, 500000U, 1000U, 500, 1500, 250, 200, 800, 0U
    };
    memset(fake, 0, sizeof(*fake));
    fake->feedback.feedback_valid = 1U;
    fake->feedback.platform_ready = 1U;
    fake->feedback.interlocks_ok = 1U;
    fake->feedback.stopped = 1U;
    RobotControlDispatcher_Init(dispatcher);
    assert(RobotMotionController_Init(
        controller, dispatcher, &fake_ops, fake, &config) == 1U);
    {
        uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
        size_t length = make_heartbeat(payload, 1U, 1U);
        feed(dispatcher, 0x1234U, 1000U, payload, length);
    }
    assert(RobotMotionController_Arm(controller, 1000U) == 1U);
    assert(RobotMotionController_GetState(controller) ==
           ROBOT_MOTION_CONTROLLER_READY);
}

static void test_stop_is_processed_while_disarmed(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    RobotMotionControllerConfig config = {
        0U, 0U, 0U, 0, 0, 0, 0, 0, 0U
    };
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    memset(&fake, 0, sizeof(fake));
    /* No valid feedback and no commissioned motion profile. */
    fake.feedback.feedback_valid = 0U;
    RobotControlDispatcher_Init(&dispatcher);
    assert(RobotMotionController_Init(
        &controller, &dispatcher, &fake_ops, &fake, &config) == 1U);

    length = make_command(payload, 1U, 1U,
                          ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    feed(&dispatcher, 0x55U, 100U, payload, length);

    assert(dispatcher.motion_controller_ready == 0U);
    assert(dispatcher.stop_slot.valid == 1U);
    RobotMotionController_Step(&controller, 100U);

    /* P0 invokes the platform stop callback before feedback is consulted. */
    assert(fake.stop_count == 1U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(dispatcher.stop_slot.valid == 0U);
    assert(dispatcher.motion_controller_ready == 0U);
}

static void test_stop_preempts_active_motion(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.apply_count == 1U);

    length = make_command(payload, 3U, 2U,
                          ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    feed(&dispatcher, 0x1234U, 2100U, payload, length);
    RobotMotionController_Step(&controller, 2100U);

    assert(fake.stop_count == 1U);
    assert(fake.apply_count == 1U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(dispatcher.set_motion_slot.valid == 0U);
    assert(controller.armed == 1U);
    assert(dispatcher.motion_controller_ready == 1U);
}

static void test_stop_preserves_arm_and_accepts_next_motion(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);

    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.apply_count == 1U);
    assert(controller.armed == 1U);

    length = make_command(payload, 3U, 2U,
                          ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    feed(&dispatcher, 0x1234U, 2100U, payload, length);
    RobotMotionController_Step(&controller, 2100U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(controller.armed == 1U);
    assert(dispatcher.motion_controller_ready == 1U);

    /* STOP completion is feedback-qualified and retains ARM authority. */
    fake.feedback.stopped = 1U;
    RobotMotionController_Step(&controller, 2200U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPED);
    assert(controller.armed == 1U);
    assert(dispatcher.motion_controller_ready == 1U);

    /* A fresh command is accepted without another BENCH_CONTROL ARM. */
    length = make_command(payload, 4U, 3U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          120, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2300U, payload, length);
    assert(dispatcher.set_motion_slot.valid == 1U);
    assert(dispatcher.set_motion_slot.command.command_id == 3U);
    RobotMotionController_Step(&controller, 2300U);
    assert(fake.apply_count == 2U);
    assert(fake.applied_linear == 120);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_MOVING);
}

static void test_disarm_preserves_active_stop_sequence(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);

    length = make_command(payload, 3U, 2U,
                          ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    feed(&dispatcher, 0x1234U, 2100U, payload, length);
    RobotMotionController_Step(&controller, 2100U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(fake.stop_count == 1U);

    /* A scheduler fault during STOPPING must not bypass stop qualification. */
    RobotMotionController_Disarm(&controller, 2200U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(controller.armed == 0U);
    assert(dispatcher.motion_controller_ready == 0U);

    fake.feedback.stopped = 1U;
    RobotMotionController_Step(&controller, 2300U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(fake.stop_count == 1U);
}

static void test_stop_feedback_loss_times_out_to_fault(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.apply_count == 1U);

    length = make_command(payload, 3U, 2U,
                          ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    feed(&dispatcher, 0x1234U, 2100U, payload, length);
    RobotMotionController_Step(&controller, 2100U);
    assert(fake.stop_count == 1U);

    /* Feedback loss during STOPPING waits for the configured stop timeout. */
    fake.feedback.feedback_valid = 0U;
    RobotMotionController_Step(&controller, 502099U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    RobotMotionController_Step(&controller, 502100U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_FAULT);
    assert((RobotMotionController_GetFaultFlags(&controller) &
            0x08000000UL) != 0U);
    assert(fake.stop_count == 2U);
}

static void test_set_motion_and_command_lease(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          250, -100, 100U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.apply_count == 1U);
    assert(fake.applied_linear == 250);
    assert(fake.applied_angular == -100);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_MOVING);
    assert(RobotMotionController_GetActiveCommandId(&controller) == 1U);

    RobotMotionController_Step(&controller, 102000U);
    assert(fake.stop_count == 1U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    fake.feedback.stopped = 1U;
    RobotMotionController_Step(&controller, 102100U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPED);
}

static void test_link_watchdog_enters_safe_standby(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.apply_count == 1U);

    RobotMotionController_Step(&controller, 501001U);
    assert(fake.stop_count == 1U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    fake.feedback.stopped = 1U;
    RobotMotionController_Step(&controller, 501100U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(dispatcher.motion_controller_ready == 0U);
}

static void test_fault_latches_and_blocks_rearm(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;

    setup(&controller, &dispatcher, &fake);
    fake.feedback.fault_flags = 0x04U;
    RobotMotionController_Step(&controller, 2000U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_FAULT);
    assert((RobotMotionController_GetFaultFlags(&controller) & 0x04U) != 0U);
    assert(dispatcher.motion_controller_ready == 0U);
    assert(RobotMotionController_Arm(&controller, 3000U) == 0U);
}

static void test_faulted_controller_consumes_late_p0_stop(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);

    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_MOVING);
    assert(fake.apply_count == 1U);

    fake.feedback.fault_flags = 0x04U;
    RobotMotionController_Step(&controller, 3000U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_FAULT);
    assert(fake.stop_count == 1U);

    /* P0 remains admissible after FAULT, but must not restart the stop path. */
    length = make_command(payload, 3U, 2U,
                          ROBOT_CONTROL_COMMAND_STOP, 0, 0, 0U);
    feed(&dispatcher, 0x1234U, 4000U, payload, length);
    assert(dispatcher.stop_slot.valid == 1U);

    RobotMotionController_Step(&controller, 4000U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_FAULT);
    assert(dispatcher.stop_slot.valid == 0U);
    assert(fake.stop_count == 1U);
    assert(fake.apply_count == 1U);

    RobotMotionController_Step(&controller, 5000U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_FAULT);
    assert(dispatcher.stop_slot.valid == 0U);
    assert(fake.stop_count == 1U);
}

static void test_drive_presets_resolve_from_stm32_profile(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    length = make_drive_preset(payload, 2U, 1U,
                               ROBOT_CONTROL_DRIVE_PRESET_FORWARD, 500U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.applied_linear == 250);
    assert(fake.applied_angular == 0);

    setup(&controller, &dispatcher, &fake);
    length = make_drive_preset(payload, 2U, 1U,
                               ROBOT_CONTROL_DRIVE_PRESET_BACKWARD, 500U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.applied_linear == -200);
    assert(fake.applied_angular == 0);

    setup(&controller, &dispatcher, &fake);
    length = make_drive_preset(payload, 2U, 1U,
                               ROBOT_CONTROL_DRIVE_PRESET_TURN_LEFT, 500U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.applied_linear == 0);
    assert(fake.applied_angular == 800);

    setup(&controller, &dispatcher, &fake);
    length = make_drive_preset(payload, 2U, 1U,
                               ROBOT_CONTROL_DRIVE_PRESET_TURN_RIGHT, 500U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(fake.applied_linear == 0);
    assert(fake.applied_angular == -800);
}

static void test_uncommissioned_profile_blocks_arm(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    RobotMotionControllerConfig config = {
        500000U, 500000U, 1000U, 500, 1500, 0, 200, 800, 0U
    };

    memset(&fake, 0, sizeof(fake));
    fake.feedback.feedback_valid = 1U;
    fake.feedback.platform_ready = 1U;
    fake.feedback.interlocks_ok = 1U;
    fake.feedback.stopped = 1U;
    RobotControlDispatcher_Init(&dispatcher);
    assert(RobotMotionController_Init(
        &controller, &dispatcher, &fake_ops, &fake, &config) == 1U);
    {
        uint8_t heartbeat[ROBOT_MOTION_MAX_MESSAGE_SIZE];
        size_t length = make_heartbeat(heartbeat, 1U, 1U);
        feed(&dispatcher, 0x1234U, 1000U, heartbeat, length);
    }
    {
        RobotMotionArmReason reason = ROBOT_MOTION_ARM_REASON_NONE;
        assert(RobotMotionController_ArmWithReason(
            &controller, 1000U, &reason) == 0U);
        assert(reason == ROBOT_MOTION_ARM_REASON_BAD_CONFIGURATION);
    }
    assert(dispatcher.motion_controller_ready == 0U);
}

static void test_bench_profile_allows_initial_arm_without_stop_proof(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    RobotMotionControllerConfig config = {
        1500000U, 1000000U, 500U, 120, 600, 100, 100, 400, 1U
    };

    memset(&fake, 0, sizeof(fake));
    fake.feedback.feedback_valid = 1U;
    fake.feedback.platform_ready = 1U;
    fake.feedback.interlocks_ok = 1U;
    fake.feedback.stopped = 0U; /* No encoder history at stationary boot. */
    RobotControlDispatcher_Init(&dispatcher);
    assert(RobotMotionController_Init(
        &controller, &dispatcher, &fake_ops, &fake, &config) == 1U);
    {
        uint8_t heartbeat[ROBOT_MOTION_MAX_MESSAGE_SIZE];
        size_t length = make_heartbeat(heartbeat, 1U, 1U);
        feed(&dispatcher, 0x1234U, 1000U, heartbeat, length);
    }

    {
        RobotMotionArmReason reason = ROBOT_MOTION_ARM_REASON_NONE;
        assert(RobotMotionController_ArmWithReason(
            &controller, 1000U, &reason) == 1U);
        assert(reason == ROBOT_MOTION_ARM_REASON_NONE);
    }
    assert(controller.armed == 1U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_READY);
    assert(dispatcher.motion_controller_ready == 1U);
}

static void test_zeroed_profile_initializes_but_cannot_arm(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    RobotMotionControllerConfig config = {
        0U, 0U, 0U, 0, 0, 0, 0, 0, 0U
    };

    memset(&fake, 0, sizeof(fake));
    fake.feedback.feedback_valid = 1U;
    fake.feedback.platform_ready = 0U;
    fake.feedback.interlocks_ok = 0U;
    fake.feedback.stopped = 1U;
    RobotControlDispatcher_Init(&dispatcher);
    assert(RobotMotionController_Init(
        &controller, &dispatcher, &fake_ops, &fake, &config) == 1U);
    {
        RobotMotionArmReason reason = ROBOT_MOTION_ARM_REASON_NONE;
        assert(RobotMotionController_ArmWithReason(
            &controller, 1000U, &reason) == 0U);
        assert(reason == ROBOT_MOTION_ARM_REASON_BAD_CONFIGURATION);
    }
    assert(dispatcher.motion_controller_ready == 0U);
    assert(dispatcher.motion_state == ROBOT_CONTROL_STATE_SAFE_STANDBY);
}

static void test_platform_failure_latches_fault(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    fake.fail_apply = 1U;
    length = make_command(payload, 2U, 1U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          100, 0, 1000U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);
    assert(RobotMotionController_GetState(&controller) ==
           ROBOT_MOTION_CONTROLLER_FAULT);
    assert(dispatcher.motion_controller_ready == 0U);
}

static void test_command_path_diagnostic_events(void)
{
    RobotMotionController controller;
    RobotControlDispatcher dispatcher;
    FakePlatform fake;
    DiagnosticCapture capture = {0};
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    setup(&controller, &dispatcher, &fake);
    RobotMotionController_SetDiagnosticObserver(
        &controller, capture_diagnostic, &capture);
    length = make_command(payload, 2U, 0xA5U,
                          ROBOT_CONTROL_COMMAND_SET_MOTION,
                          125, -200, 400U);
    feed(&dispatcher, 0x1234U, 2000U, payload, length);
    RobotMotionController_Step(&controller, 2000U);

    assert(capture.count == 2U);
    assert(capture.code[0] == 0x0016U);
    assert(capture.command_id[0] == 0xA5U);
    assert(capture.arg0[0] == ROBOT_CONTROL_COMMAND_SET_MOTION);
    assert(capture.arg1[0] == 400);
    assert(capture.arg2[0] == 0x1234U);
    assert(capture.arg3[0] == 2000U);
    assert(capture.code[1] == 0x0017U);
    assert(capture.command_id[1] == 0xA5U);
    assert(capture.arg0[1] == 125);
    assert(capture.arg1[1] == -200);
    assert(capture.arg2[1] == ROBOT_MOTION_PLATFORM_OK);
    assert(capture.flags[1] == 2U);
    assert(fake.apply_count == 1U);
}

int main(void)
{
    test_stop_is_processed_while_disarmed();
    test_stop_preempts_active_motion();
    test_stop_preserves_arm_and_accepts_next_motion();
    test_disarm_preserves_active_stop_sequence();
    test_stop_feedback_loss_times_out_to_fault();
    test_set_motion_and_command_lease();
    test_link_watchdog_enters_safe_standby();
    test_fault_latches_and_blocks_rearm();
    test_faulted_controller_consumes_late_p0_stop();
    test_drive_presets_resolve_from_stm32_profile();
    test_uncommissioned_profile_blocks_arm();
    test_bench_profile_allows_initial_arm_without_stop_proof();
    test_zeroed_profile_initializes_but_cannot_arm();
    test_platform_failure_latches_fault();
    test_command_path_diagnostic_events();
    puts("ROBOT MOTION controller tests: PASS");
    return 0;
}
