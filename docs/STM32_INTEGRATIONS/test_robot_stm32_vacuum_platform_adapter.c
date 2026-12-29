#include "robot_stm32_vacuum_platform_adapter.h"
#include "robot_motion_diagnostic_v1.h"
#include "robot_motion_controller.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static TIM_TypeDef g_tim2_instance;
TIM_HandleTypeDef htim2 = { &g_tim2_instance };
static uint8_t g_fail_set_wheel = 0U;
static uint8_t g_fail_start_zero = 0U;
static uint8_t g_fail_coast = 0U;
static uint8_t g_live_snapshot_clock = 0U;

typedef struct { uint8_t count; uint16_t code[4]; int32_t wheel[4]; int32_t command[4]; uint32_t arg2[4]; uint32_t arg3[4]; } StartupDiagnosticCapture;
static void capture_startup_diagnostic(void *context, uint32_t timestamp_us,
    uint16_t event_code, uint8_t flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3)
{
    StartupDiagnosticCapture *capture = (StartupDiagnosticCapture *)context;
    uint8_t i = capture->count;
    (void)timestamp_us; (void)flags; (void)command_id;
    if (i >= 4U) return;
    capture->code[i] = event_code;
    capture->wheel[i] = arg0;
    capture->command[i] = arg1;
    capture->arg2[i] = arg2;
    capture->arg3[i] = arg3;
    capture->count++;
}


RobotL298nStatus RobotL298nDrive_StartZero(RobotL298nDrive *drive)
{
    if ((drive == NULL) || (drive->initialized == 0U))
        return ROBOT_L298N_BAD_STATE;
    if (g_fail_start_zero != 0U)
        return ROBOT_L298N_PWM_ERROR;
    drive->started = 1U;
    drive->left_command_permille = 0;
    drive->right_command_permille = 0;
    drive->left_prepared_direction = 0;
    drive->right_prepared_direction = 0;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_PrepareDirection(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel,
    int8_t direction)
{
    int16_t *command;
    int8_t *prepared;
    if ((drive == NULL) || (drive->started == 0U) ||
        ((direction != -1) && (direction != 1)))
        return ROBOT_L298N_BAD_STATE;
    command = (wheel == ROBOT_L298N_WHEEL_LEFT) ?
              &drive->left_command_permille : &drive->right_command_permille;
    prepared = (wheel == ROBOT_L298N_WHEEL_LEFT) ?
               &drive->left_prepared_direction :
               &drive->right_prepared_direction;
    if (*command != 0)
        return ROBOT_L298N_DIRECTION_CHANGE_REQUIRED;
    *prepared = direction;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_SetWheel(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel,
    int16_t command_permille)
{
    int16_t previous;
    int16_t *command;
    int8_t *prepared;
    int8_t requested_direction;

    if ((drive == NULL) || (drive->started == 0U))
        return ROBOT_L298N_BAD_STATE;
    if (g_fail_set_wheel != 0U)
        return ROBOT_L298N_PWM_ERROR;

    command = (wheel == ROBOT_L298N_WHEEL_LEFT) ?
              &drive->left_command_permille : &drive->right_command_permille;
    prepared = (wheel == ROBOT_L298N_WHEEL_LEFT) ?
               &drive->left_prepared_direction :
               &drive->right_prepared_direction;
    previous = *command;

    if (command_permille == 0)
    {
        *command = 0;
        *prepared = 0;
        return ROBOT_L298N_OK;
    }

    requested_direction = (command_permille < 0) ? -1 : 1;
    if ((previous != 0) &&
        (((previous < 0) ? -1 : 1) != requested_direction))
    {
        *command = 0;
        *prepared = 0;
        return ROBOT_L298N_DIRECTION_CHANGE_REQUIRED;
    }
    if (*prepared != requested_direction)
        return ROBOT_L298N_DIRECTION_NOT_PREPARED;

    *command = command_permille;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_Coast(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel)
{
    if ((drive == NULL) || (drive->started == 0U))
        return ROBOT_L298N_BAD_STATE;
    if (g_fail_coast != 0U)
        return ROBOT_L298N_PWM_ERROR;
    if (wheel == ROBOT_L298N_WHEEL_LEFT)
    {
        drive->left_command_permille = 0;
        drive->left_prepared_direction = 0;
    }
    else
    {
        drive->right_command_permille = 0;
        drive->right_prepared_direction = 0;
    }
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_Stop(RobotL298nDrive *drive)
{
    if ((drive == NULL) || (drive->started == 0U))
        return ROBOT_L298N_BAD_STATE;
    drive->left_command_permille = 0;
    drive->right_command_permille = 0;
    drive->left_prepared_direction = 0;
    drive->right_prepared_direction = 0;
    return ROBOT_L298N_OK;
}

static RobotWheelEncoderSnapshot g_snapshot;
static uint8_t g_snapshot_available = 1U;

uint8_t RobotWheelEncoder_GetSnapshot(
    const RobotWheelEncoder *encoder,
    RobotWheelEncoderSnapshot *out_snapshot)
{
    if ((encoder == NULL) || (out_snapshot == NULL) ||
        (g_snapshot_available == 0U))
        return 0U;
    *out_snapshot = g_snapshot;
    if (g_live_snapshot_clock != 0U)
        out_snapshot->snapshot_timestamp_us = g_tim2_instance.CNT;
    return 1U;
}

static RobotStm32VacuumPlatformAdapterConfig make_config(void)
{
    RobotStm32VacuumPlatformAdapterConfig config;
    memset(&config, 0, sizeof(config));
    config.wheel[ROBOT_WHEEL_ENCODER_LEFT].counts_per_revolution = 720U;
    config.wheel[ROBOT_WHEEL_ENCODER_LEFT].wheel_circumference_um = 191640U;
    config.wheel[ROBOT_WHEEL_ENCODER_LEFT].max_edge_age_us = 100000U;
    config.wheel[ROBOT_WHEEL_ENCODER_RIGHT] =
        config.wheel[ROBOT_WHEEL_ENCODER_LEFT];
    config.differential_drive.track_width_mm = 300U;
    config.differential_drive.max_wheel_speed_mm_s = 500;
    config.differential_drive.max_pwm_permille = 1000U;
    config.differential_drive.kp_q8 = 256U;
    config.differential_drive.ki_q8 = 0U;
    config.differential_drive.integral_limit_permille = 500;
    config.differential_drive.max_update_interval_us = 100000U;
    for (uint8_t wheel = 0U; wheel < 2U; ++wheel)
    {
        config.startup[wheel].startup_duty_permille = 200U;
        config.startup[wheel].first_edge_timeout_us = 50000U;
        config.startup[wheel].pulse_period_timeout_us = 50000U;
    }
    for (uint8_t wheel = 0U; wheel < 2U; ++wheel)
    {
        config.stop[wheel].counts_per_revolution = 720U;
        config.stop[wheel].wheel_circumference_um = 191640U;
        config.stop[wheel].max_qualified_speed_mm_s = 10U;
        config.stop[wheel].min_coast_quiet_us = 50000U;
    }
    return config;
}

static void test_atomic_pair_projection_and_independent_estimates(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotStm32VacuumPlatformFeedback feedback;

    memset(&encoder, 0, sizeof(encoder));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 101000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 10U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 20U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 20000U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] = 10000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 100000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 100000U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_RIGHT, -1, 1000U) == 1U);

    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetFeedback(
        &adapter, &feedback) == 1U);

    assert(feedback.snapshot_valid == 1U);
    assert(feedback.feedback_valid == 1U);
    assert(feedback.valid_mask == ROBOT_STM32_VACUUM_WHEELS_VALID);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].pulse_count == 10U);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].pulse_count == 20U);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].signed_speed_mm_s == 13);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].signed_speed_mm_s == -26);
}

static void test_direction_transition_invalidates_only_affected_wheel(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotStm32VacuumPlatformFeedback feedback;

    memset(&encoder, 0, sizeof(encoder));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 101000U;
    for (uint8_t wheel = 0U; wheel < 2U; ++wheel)
    {
        g_snapshot.edge_seen[wheel] = 1U;
        g_snapshot.pulse_period_us[wheel] = 20000U;
        g_snapshot.last_edge_timestamp_us[wheel] = 100000U;
    }

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_RIGHT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, -1, 95000U) == 1U);

    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetFeedback(
        &adapter, &feedback) == 1U);
    assert(feedback.feedback_valid == 0U);
    assert(feedback.valid_mask == ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_SPEED_DIRECTION_UNKNOWN);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].status ==
           ROBOT_WHEEL_SPEED_VALID);
}

static void test_stale_and_no_edge_are_not_valid_zero_speed(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotStm32VacuumPlatformFeedback feedback;

    memset(&encoder, 0, sizeof(encoder));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 102000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 50000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, 1, 100U) == 1U);
    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 100;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 100;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetFeedback(
        &adapter, &feedback) == 1U);
    assert(feedback.feedback_valid == 0U);
    assert(feedback.valid_mask == 0U);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_SPEED_STALE);
    assert(feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].status ==
           ROBOT_WHEEL_SPEED_NO_EDGE);
    /*
     * Encoder refresh publishes estimator state only. It must not be used as
     * an implicit PI/output gate; the traction service evaluates active_mask
     * and owns output/fault transitions.
     */
    assert(feedback.control_valid == 0U);
    assert(adapter.control.control_valid == 1U);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 100);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 100);
}

static void test_snapshot_failure_invalidates_published_feedback(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotStm32VacuumPlatformFeedback feedback;

    memset(&encoder, 0, sizeof(encoder));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 1000U;
    g_snapshot_available = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 100;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 100;
    adapter.pi_clock_valid = 1U;
    g_snapshot_available = 0U;
    g_snapshot.snapshot_timestamp_us = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_GetFeedback(
        &adapter, &feedback) == 0U);
    assert(adapter.control.control_valid == 0U);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 0);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 0);
    assert(adapter.pi_clock_valid == 0U);
    g_snapshot_available = 1U;
}


static void test_differential_targets_and_pi_are_feedback_gated(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotStm32VacuumPlatformFeedback feedback;
    RobotStm32VacuumPlatformControlOutput control;

    memset(&encoder, 0, sizeof(encoder));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 100000U;
    for (uint8_t wheel = 0U; wheel < 2U; ++wheel)
    {
        g_snapshot.edge_seen[wheel] = 1U;
        g_snapshot.pulse_count[wheel] = 20U;
        g_snapshot.pulse_period_us[wheel] = 20000U;
        g_snapshot.last_edge_timestamp_us[wheel] = 100000U;
    }

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_RIGHT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetFeedback(
        &adapter, &feedback) == 1U);
    assert(feedback.feedback_valid == 1U);

    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 200, 1000) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetControlOutput(
        &adapter, &control) == 1U);
    assert(control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_LEFT] == 50);
    assert(control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] == 350);
    assert(control.control_valid == 0U);

    /* First valid sample establishes the PI time origin; it is not integrated. */
    assert(RobotStm32VacuumPlatformAdapter_UpdateWheelControl(
        &adapter) == 0U);

    g_snapshot.snapshot_timestamp_us = 110000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 110000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 110000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateWheelControl(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetControlOutput(
        &adapter, &control) == 1U);
    assert(control.control_valid == 1U);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 137);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 1000);

    /* A reversal inside the measured pulse interval invalidates PI feedback. */
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, -1, 105000U) == 1U);
    g_snapshot.snapshot_timestamp_us = 120000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 120000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 120000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateWheelControl(
        &adapter) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_GetControlOutput(
        &adapter, &control) == 1U);
    assert(control.control_valid == 0U);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 0);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 0);
}


static void test_l298n_binding_and_nonblocking_reversal(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_fail_set_wheel = 0U;
    g_live_snapshot_clock = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 10U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 10U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 1000U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(drive.started == 0U);
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(
        &adapter) == 1U);
    assert(drive.started == 1U);

    /*
     * A coherent live capture snapshot plus initialized/started zero-output
     * bridge is sufficient for the initial supervised bench ARM state. No
     * encoder speed is fabricated from the one-edge/no-period estimator state.
     */
    {
        RobotMotionPlatformFeedback motion_feedback;
        assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
            &adapter) == 1U);
        assert(RobotStm32VacuumPlatformAdapter_ReadMotionFeedback(
            &adapter, &motion_feedback) == ROBOT_MOTION_PLATFORM_OK);
        assert(motion_feedback.feedback_valid == 1U);
        assert(motion_feedback.platform_ready == 1U);
        assert(motion_feedback.interlocks_ok == 1U);
        assert(motion_feedback.stopped == 1U);
        assert(adapter.feedback.feedback_valid == 0U);
    }

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 0U);
    assert(adapter.drive == &drive);
    assert(adapter.drive_started == 1U);

    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 250;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 250;
    g_tim2_instance.CNT = 1000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 250);
    assert(drive.right_command_permille == 250);

    /* A left reversal coasts first; right wheel may keep its current sign. */
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = -300;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 150;
    g_tim2_instance.CNT = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 150);
    assert(adapter.direction[ROBOT_WHEEL_ENCODER_LEFT].applied_direction == 0);

    /* First post-coast snapshot starts the encoder quiet window. */
    g_tim2_instance.CNT = 2001U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);

    g_tim2_instance.CNT = 51999U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 0);

    g_tim2_instance.CNT = 52000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 0);

    g_tim2_instance.CNT = 52001U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == -300);
    assert(adapter.direction[ROBOT_WHEEL_ENCODER_LEFT].applied_direction == -1);

    /* Invalid control feedback coasts both wheels and invalidates direction. */
    adapter.control.control_valid = 0U;
    g_tim2_instance.CNT = 53000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(adapter.direction[ROBOT_WHEEL_ENCODER_LEFT].applied_direction == 0);
    assert(adapter.direction[ROBOT_WHEEL_ENCODER_RIGHT].applied_direction == 0);
    g_live_snapshot_clock = 0U;
}


static void test_no_edge_history_never_authorizes_reversal(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_live_snapshot_clock = 0U;
    g_snapshot.capture_active = 1U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(&adapter) == 1U);

    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.updated_at_us = 1000U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 200;
    g_tim2_instance.CNT = 1000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(&adapter) == 1U);
    assert(drive.left_command_permille == 200);

    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = -200;
    g_tim2_instance.CNT = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(&adapter) == 1U);
    assert(drive.left_command_permille == 0);

    /* Deadtime alone cannot authorize reverse when the encoder has no edge history. */
    g_tim2_instance.CNT = 52000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(&adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(adapter.stop_qualifier[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_STOP_UNKNOWN);
}

static void test_l298n_output_failure_latches_fault_and_stops(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_fail_set_wheel = 0U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(
        &adapter) == 1U);

    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 100;
    g_fail_set_wheel = 1U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_GetOutputFault(&adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 0U);
    g_fail_set_wheel = 0U;
}



static void test_coast_failure_latches_fault_and_requests_stop(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_fail_set_wheel = 0U;
    g_fail_start_zero = 0U;
    g_fail_coast = 0U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(
        &adapter) == 1U);

    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 250;
    g_tim2_instance.CNT = 1000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 250);

    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = -250;
    g_fail_coast = 1U;
    g_tim2_instance.CNT = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_GetOutputFault(&adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 0U);
    g_fail_coast = 0U;
}

static void test_pwm_start_failure_latches_adapter_output_fault(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;
    g_fail_start_zero = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(
        &adapter) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_GetOutputFault(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 0U);
    g_fail_start_zero = 0U;
}


static void test_stale_pi_duty_expires_to_l298n_coast(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(
        &adapter) == 1U);

    adapter.control.target_valid = 1U;
    adapter.control.control_valid = 1U;
    adapter.control.updated_at_us = 1000U;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 100;
    adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 100;

    g_tim2_instance.CNT = 1000U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 100);
    assert(drive.right_command_permille == 100);

    /* The PI result is older than max_update_interval_us: both wheels coast. */
    g_tim2_instance.CNT = 101001U;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
        &adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(adapter.direction[ROBOT_WHEEL_ENCODER_LEFT].applied_direction == 0);
    assert(adapter.direction[ROBOT_WHEEL_ENCODER_RIGHT].applied_direction == 0);
}


static void test_motion_platform_ops_bridge_readiness_and_stop_feedback(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotMotionPlatformFeedback motion_feedback;
    const RobotMotionPlatformOps *ops =
        RobotStm32VacuumPlatformAdapter_GetMotionPlatformOps();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_snapshot_available = 1U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;

    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 101000U;
    for (uint8_t wheel = 0U; wheel < 2U; ++wheel)
    {
        g_snapshot.edge_seen[wheel] = 1U;
        g_snapshot.pulse_period_us[wheel] = 20000U;
        g_snapshot.last_edge_timestamp_us[wheel] = 100000U;
    }

    assert(ops != NULL);
    assert(ops->read_feedback != NULL);
    assert(ops->apply_body_velocity != NULL);
    assert(ops->request_stop != NULL);

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_RIGHT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);

    assert(ops->read_feedback(&adapter, &motion_feedback) ==
           ROBOT_MOTION_PLATFORM_OK);
    assert(motion_feedback.feedback_valid == 1U);
    assert(motion_feedback.platform_ready == 0U);
    assert(motion_feedback.interlocks_ok == 0U);
    assert(motion_feedback.stopped == 0U);

    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(&adapter) == 1U);

    /* Callback stores a bounded body target; it does not write PWM inline. */
    assert(ops->apply_body_velocity(&adapter, 200, 0) ==
           ROBOT_MOTION_PLATFORM_OK);
    assert(adapter.control.target_valid == 1U);
    assert(adapter.control.target_wheel_speed_mm_s[0] == 200);
    assert(adapter.control.target_wheel_speed_mm_s[1] == 200);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);

    /* Seed a valid output to prove request_stop coasts both wheels. */
    adapter.control.control_valid = 1U;
    adapter.control.updated_at_us = g_snapshot.snapshot_timestamp_us;
    adapter.control.wheel_duty_permille[0] = 200;
    adapter.control.wheel_duty_permille[1] = 200;
    g_tim2_instance.CNT = g_snapshot.snapshot_timestamp_us;
    assert(RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(&adapter) == 1U);
    assert(drive.left_command_permille == 200);
    assert(drive.right_command_permille == 200);

    assert(ops->request_stop(&adapter) == ROBOT_MOTION_PLATFORM_OK);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(adapter.control.target_wheel_speed_mm_s[0] == 0);
    assert(adapter.control.target_wheel_speed_mm_s[1] == 0);
    assert(adapter.control.control_valid == 0U);

    /*
     * A stop request coasts the outputs but does not itself prove the wheels
     * quiet. The live adapter remains ready and software interlocks remain
     * closed; the encoder quiet qualifier must still complete.
     */
    assert(ops->read_feedback(&adapter, &motion_feedback) ==
           ROBOT_MOTION_PLATFORM_OK);
    assert(motion_feedback.stopped == 0U);
    assert(motion_feedback.platform_ready == 1U);
    assert(motion_feedback.interlocks_ok == 1U);
}



static void test_firmware_controller_binding_stays_fail_closed(void)
{
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotControlDispatcher dispatcher;
    RobotMotionController controller;
    RobotMotionControllerConfig config = {0};
    const RobotMotionPlatformOps *ops =
        RobotStm32VacuumPlatformAdapter_GetMotionPlatformOps();

    RobotControlDispatcher_Init(&dispatcher);
    memset(&controller, 0, sizeof(controller));

    assert(ops != NULL);
    assert(RobotMotionController_Init(
        &controller, &dispatcher, ops, &adapter, &config) == 1U);
    assert(controller.dispatcher == &dispatcher);
    assert(controller.platform == ops);
    assert(controller.platform_context == &adapter);
    assert(controller.initialized == 1U);
    assert(controller.state == ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(controller.armed == 0U);
    assert(dispatcher.motion_controller_ready == 0U);

    assert(ops->read_feedback(&adapter, &controller.feedback) ==
           ROBOT_MOTION_PLATFORM_ERROR);
    assert(RobotMotionController_Arm(&controller, 1000U) == 0U);

    RobotMotionController_Step(&controller, 2000U);
    assert(controller.state == ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(controller.armed == 0U);
    assert(controller.fault_flags == 0U);
    assert(dispatcher.motion_controller_ready == 0U);
    assert(adapter.initialized == 0U);
    assert(adapter.drive_started == 0U);
}

static void test_single_cycle_startup_shared_handoff_and_common_fault(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    StartupDiagnosticCapture startup_capture = {0};

    config.startup[ROBOT_WHEEL_ENCODER_LEFT].startup_duty_permille = 500U;
    config.startup[ROBOT_WHEEL_ENCODER_RIGHT].startup_duty_permille = 500U;
    config.startup[ROBOT_WHEEL_ENCODER_LEFT].first_edge_timeout_us = 100000U;
    config.startup[ROBOT_WHEEL_ENCODER_RIGHT].first_edge_timeout_us = 100000U;

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_snapshot_available = 1U;
    g_live_snapshot_clock = 0U;
    g_fail_start_zero = 0U;
    g_fail_set_wheel = 0U;
    g_fail_coast = 0U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 1000U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(&adapter) == 1U);
    RobotStm32VacuumPlatformAdapter_SetDiagnosticObserver(
        &adapter, capture_startup_diagnostic, &startup_capture);
    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 100, 0) == 1U);

    /* Cycle 1: prepare direction only. No nonzero PWM before a fresh baseline. */
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_STARTUP);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_STARTUP);
    assert(adapter.startup_baseline_pending[ROBOT_WHEEL_ENCODER_LEFT] == 1U);
    assert(adapter.startup_baseline_pending[ROBOT_WHEEL_ENCODER_RIGHT] == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);

    /* Cycle 2: snapshot after direction prepare; capture baselines, then PWM. */
    g_snapshot.snapshot_timestamp_us = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_RIGHT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);
    assert(drive.left_command_permille == 500);
    assert(drive.right_command_permille == 500);
    assert(startup_capture.count == 2U);
    assert(startup_capture.code[0] == 0x0018U);
    assert(startup_capture.code[1] == 0x0018U);
    assert(startup_capture.wheel[0] == ROBOT_WHEEL_ENCODER_LEFT);
    assert(startup_capture.wheel[1] == ROBOT_WHEEL_ENCODER_RIGHT);
    assert(startup_capture.command[0] == 500);
    assert(startup_capture.command[1] == 500);

    /* Left's first edge stops its ramp; the last startup duty is held. */
    g_snapshot.snapshot_timestamp_us = 3000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 0U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 3000U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_RIGHT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_STARTUP);
    assert(drive.left_command_permille == 500);
    assert(drive.right_command_permille == 500);

    /* Second left edge qualifies its independent CLOSED_LOOP; right still acquires. */
    g_snapshot.snapshot_timestamp_us = 3500U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 2U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 500U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 3500U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_STARTUP_READY);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_RIGHT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_STARTUP);
    assert(drive.left_command_permille == 500);
    assert(drive.right_command_permille == 500);

    /* Right first edge establishes its own period window, but is not yet valid. */
    g_snapshot.snapshot_timestamp_us = 4000U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 3U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 4000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] = 0U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 4000U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_RIGHT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(drive.left_command_permille == 500);
    assert(drive.right_command_permille == 500);

    /* Right wheel independently hands off once its period qualifies. */
    g_snapshot.snapshot_timestamp_us = 5000U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 4U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 5000U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 2U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] = 1000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 5000U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.handoff_complete == 1U);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(adapter.control.control_valid == 1U);
    assert(drive.left_command_permille == 500);
    assert(drive.right_command_permille == 500);

    /* A post-handoff loss on one active wheel latches a common two-wheel fault. */
    g_snapshot.snapshot_timestamp_us = 6000U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 0U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 6000U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 0U);
    assert(adapter.traction_fault_latched == 1U);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_FAULT);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_FAULT);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(RobotStm32VacuumPlatformAdapter_GetOutputFault(&adapter) == 1U);
    assert(startup_capture.count == 3U);
    assert(startup_capture.code[2] ==
           ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT);
    assert(startup_capture.wheel[2] ==
           ROBOT_STM32_TRACTION_FAULT_ACTIVE_FEEDBACK_LOST);
    assert(((uint32_t)startup_capture.command[2] & 0x03U) ==
           ROBOT_WHEEL_ENCODER_LEFT);
    assert((uint16_t)startup_capture.arg2[2] == 500U);
    assert((uint16_t)startup_capture.arg3[2] == 500U);
    assert((((uint32_t)startup_capture.command[2] >> 12) & 0x07U) ==
           ROBOT_WHEEL_SPEED_NO_PERIOD);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 0U);
    assert(startup_capture.count == 3U);
    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 100, 0) == 0U);
}

static void test_split_pi_ignores_zero_target_wheel_feedback(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    RobotStm32VacuumPlatformControlOutput control;

    memset(&encoder, 0, sizeof(encoder));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 100000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 20U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] = 20000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 100000U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_RIGHT, 1, 1000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);

    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 150, 1000) == 1U);
    assert(adapter.control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_LEFT] == 0);
    assert(adapter.control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] == 300);

    /* First active sample establishes the PI time origin. */
    assert(RobotStm32VacuumPlatformAdapter_UpdateWheelControl(&adapter) == 0U);

    g_snapshot.snapshot_timestamp_us = 110000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 110000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
        &adapter) == 1U);
    assert(adapter.feedback.feedback_valid == 0U);
    assert(RobotStm32VacuumPlatformAdapter_UpdateWheelControl(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_GetControlOutput(
        &adapter, &control) == 1U);
    assert(control.active_mask == ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID);
    assert(control.control_valid == 1U);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 0);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] > 0);
    assert(adapter.feedback.feedback_valid == 0U);
    assert(adapter.feedback.control_valid == 1U);
}

static void test_zero_target_wheel_is_excluded_from_control_gate(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    int16_t right_hold_duty;
    int32_t right_integral_before_reacquisition;
    uint32_t pi_last_update_us;

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_snapshot_available = 1U;
    g_live_snapshot_clock = 0U;
    g_fail_start_zero = 0U;
    g_fail_set_wheel = 0U;
    g_fail_coast = 0U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 1000U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(&adapter) == 1U);

    /* v=150 mm/s, omega=1000 mrad/s, track=300 mm => left=0, right=300. */
    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 150, 1000) == 1U);
    assert(adapter.control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_LEFT] == 0);
    assert(adapter.control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] == 300);

    /*
     * Reproduce the production app order: refresh encoder feedback before
     * every traction-service turn. The inactive left wheel has no edges.
     */
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.active_mask == ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_INACTIVE);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_STARTUP);

    g_snapshot.snapshot_timestamp_us = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 200);

    g_snapshot.snapshot_timestamp_us = 3000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 2U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] = 1000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 3000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(adapter.feedback.feedback_valid == 0U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);

    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_INACTIVE);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(adapter.handoff_complete == 1U);
    assert(adapter.feedback.feedback_valid == 0U);
    assert(adapter.feedback.control_valid == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 200);

    /* The next pre-service pair refresh must not erase the active wheel PI. */
    g_snapshot.snapshot_timestamp_us = 4000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(adapter.feedback.feedback_valid == 0U);
    assert(adapter.feedback.control_valid == 1U);
    assert(adapter.pi_clock_valid == 1U);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 200);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(adapter.pi_clock_valid == 1U);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille > 0);
    right_hold_duty = drive.right_command_permille;
    right_integral_before_reacquisition =
        adapter.pi_state[ROBOT_WHEEL_ENCODER_RIGHT].integral_permille;
    pi_last_update_us = adapter.last_pi_update_us;
    assert(pi_last_update_us == 4000U);

    /*
     * A second wheel becoming active closes the shared PI update gate.
     * The already-running wheel holds its applied duty while the new wheel
     * executes its own startup acquisition.
     */
    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 200, 1000) == 1U);
    assert(adapter.control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_LEFT] == 50);
    assert(adapter.control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] == 350);

    g_snapshot.snapshot_timestamp_us = 5000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_STARTUP);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(drive.right_command_permille == right_hold_duty);
    assert(adapter.last_pi_update_us == 5000U);

    g_snapshot.snapshot_timestamp_us = 6000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);
    assert(drive.right_command_permille == right_hold_duty);
    assert(adapter.last_pi_update_us == 6000U);

    g_snapshot.snapshot_timestamp_us = 7000U;
    g_snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 0U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 7000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT].status ==
           ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(drive.right_command_permille == right_hold_duty);
    assert(adapter.last_pi_update_us == pi_last_update_us);

    g_snapshot.snapshot_timestamp_us = 8000U;
    g_snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 2U;
    g_snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000U;
    g_snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 8000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.handoff_complete == 1U);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_CLOSED_LOOP);
    assert(drive.right_command_permille == right_hold_duty);
    assert(adapter.pi_state[ROBOT_WHEEL_ENCODER_RIGHT].integral_permille ==
           right_integral_before_reacquisition);
    assert(adapter.last_pi_update_us == 8000U);

    /* The existing peer resumes PI on the following tick using its preserved
     * integrator and the new target, without a second startup handoff. */
    g_snapshot.snapshot_timestamp_us = 9000U;
    assert(RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(adapter.last_pi_update_us == 9000U);
    assert(drive.right_command_permille >= right_hold_duty);
}


static void test_zero_target_cancels_prepared_direction_before_pwm(void)
{
    RobotWheelEncoder encoder;
    RobotL298nDrive drive;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    memset(&drive, 0, sizeof(drive));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    memset(&g_tim2_instance, 0, sizeof(g_tim2_instance));
    g_snapshot_available = 1U;
    g_live_snapshot_clock = 0U;
    g_fail_start_zero = 0U;
    g_fail_set_wheel = 0U;
    g_fail_coast = 0U;
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    drive.initialized = 1U;
    g_snapshot.capture_active = 1U;
    g_snapshot.snapshot_timestamp_us = 1000U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_AttachDrive(
        &adapter, &drive, 50000U) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_StartDrive(&adapter) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 100, 0) == 1U);

    /* First service prepares direction but intentionally does not energize. */
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(drive.left_prepared_direction == 1);
    assert(drive.right_prepared_direction == 1);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(adapter.startup_baseline_pending[ROBOT_WHEEL_ENCODER_LEFT] == 1U);

    /* A zero target before baseline/PWM must explicitly COAST and clear tokens. */
    assert(RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
        &adapter, 0, 0) == 1U);
    g_snapshot.snapshot_timestamp_us = 2000U;
    assert(RobotStm32VacuumPlatformAdapter_Service(&adapter) == 1U);
    assert(drive.left_prepared_direction == 0);
    assert(drive.right_prepared_direction == 0);
    assert(drive.left_command_permille == 0);
    assert(drive.right_command_permille == 0);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] == WHEEL_CONTROL_INACTIVE);
    assert(adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] == WHEEL_CONTROL_INACTIVE);
    assert(adapter.startup_baseline_pending[ROBOT_WHEEL_ENCODER_LEFT] == 0U);
    assert(adapter.startup_baseline_pending[ROBOT_WHEEL_ENCODER_RIGHT] == 0U);
}

static void test_invalid_configuration_and_arguments(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();

    memset(&encoder, 0, sizeof(encoder));
    encoder.initialized = 1U;
    encoder.capture_active = 1U;
    config.wheel[ROBOT_WHEEL_ENCODER_RIGHT].max_edge_age_us = 0U;

    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 0U);
    config = make_config();
    config.differential_drive.max_update_interval_us = UINT32_MAX;
    assert(RobotStm32VacuumPlatformAdapter_Init(
        &adapter, &encoder, &config) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_Init(
        NULL, &encoder, &config) == 0U);
    assert(RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
        &adapter, ROBOT_WHEEL_ENCODER_LEFT, 1, 0U) == 0U);
}

static void test_startup_duty_ram_pair_and_safe_idle_gate(void)
{
    RobotWheelEncoder encoder;
    RobotStm32VacuumPlatformAdapter adapter = {0};
    RobotStm32VacuumPlatformAdapterConfig config = make_config();
    memset(&encoder, 0, sizeof(encoder));
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    encoder.initialized = 1U; encoder.capture_active = 1U;
    g_snapshot.capture_active = 1U; g_snapshot.snapshot_timestamp_us = 1000U;
    assert(RobotStm32VacuumPlatformAdapter_Init(&adapter, &encoder, &config) == 1U);
    assert(RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(&adapter,0U,1000U)==1U);
    assert(adapter.config.startup[0].startup_duty_permille==0U);
    assert(adapter.config.startup[1].startup_duty_permille==1000U);
    assert(config.startup[0].startup_duty_permille==200U);
    assert(config.startup[1].startup_duty_permille==200U);
    assert(RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(&adapter,1001U,100U)==0U);
    assert(adapter.config.startup[0].startup_duty_permille==0U);
    adapter.wheel_mode[0]=WHEEL_CONTROL_STARTUP;
    assert(RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(&adapter,300U,400U)==0U);
    adapter.wheel_mode[0]=WHEEL_CONTROL_INACTIVE; adapter.active_mask=2U;
    assert(RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(&adapter,300U,400U)==0U);
    adapter.active_mask=0U;
    assert(RobotStm32VacuumPlatformAdapter_ResetStartupDutyPermille(&adapter)==1U);
    assert(adapter.config.startup[0].startup_duty_permille==500U);
    assert(adapter.config.startup[1].startup_duty_permille==500U);
}

int main(void)
{
    test_startup_duty_ram_pair_and_safe_idle_gate();
    test_atomic_pair_projection_and_independent_estimates();
    test_direction_transition_invalidates_only_affected_wheel();
    test_stale_and_no_edge_are_not_valid_zero_speed();
    test_snapshot_failure_invalidates_published_feedback();
    test_differential_targets_and_pi_are_feedback_gated();
    test_l298n_binding_and_nonblocking_reversal();
    test_no_edge_history_never_authorizes_reversal();
    test_l298n_output_failure_latches_fault_and_stops();
    test_coast_failure_latches_fault_and_requests_stop();
    test_pwm_start_failure_latches_adapter_output_fault();
    test_stale_pi_duty_expires_to_l298n_coast();
    test_motion_platform_ops_bridge_readiness_and_stop_feedback();
    test_firmware_controller_binding_stays_fail_closed();
    test_single_cycle_startup_shared_handoff_and_common_fault();
    test_split_pi_ignores_zero_target_wheel_feedback();
    test_zero_target_wheel_is_excluded_from_control_gate();
    test_zero_target_cancels_prepared_direction_before_pwm();
    test_invalid_configuration_and_arguments();
    puts("ROBOT STM32 VACUUM PLATFORM ADAPTER tests: PASS");
    return 0;
}
