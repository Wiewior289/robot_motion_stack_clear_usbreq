#include "robot_stm32_vacuum_platform_adapter.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static TIM_TypeDef g_tim2_instance;
TIM_HandleTypeDef htim2 = { &g_tim2_instance };
static uint8_t g_fail_set_wheel = 0U;
static uint8_t g_fail_start_zero = 0U;
static uint8_t g_fail_coast = 0U;
static uint8_t g_live_snapshot_clock = 0U;


RobotL298nStatus RobotL298nDrive_StartZero(RobotL298nDrive *drive)
{
    if ((drive == NULL) || (drive->initialized == 0U))
        return ROBOT_L298N_BAD_STATE;
    if (g_fail_start_zero != 0U)
        return ROBOT_L298N_PWM_ERROR;
    drive->started = 1U;
    drive->left_command_permille = 0;
    drive->right_command_permille = 0;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_PrepareDirection(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel,
    int8_t direction)
{
    int16_t *command;
    if ((drive == NULL) || (drive->started == 0U) ||
        ((direction != -1) && (direction != 1)))
        return ROBOT_L298N_BAD_STATE;
    command = (wheel == ROBOT_L298N_WHEEL_LEFT) ?
              &drive->left_command_permille : &drive->right_command_permille;
    if (*command != 0)
        return ROBOT_L298N_DIRECTION_CHANGE_REQUIRED;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_SetWheel(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel,
    int16_t command_permille)
{
    int16_t previous;
    int16_t *command;
    if ((drive == NULL) || (drive->started == 0U))
        return ROBOT_L298N_BAD_STATE;
    if (g_fail_set_wheel != 0U)
        return ROBOT_L298N_PWM_ERROR;

    command = (wheel == ROBOT_L298N_WHEEL_LEFT) ?
              &drive->left_command_permille : &drive->right_command_permille;
    previous = *command;
    if ((previous != 0) && (command_permille != 0) &&
        (((previous < 0) != (command_permille < 0))))
    {
        *command = 0;
        return ROBOT_L298N_DIRECTION_CHANGE_REQUIRED;
    }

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
        drive->left_command_permille = 0;
    else
        drive->right_command_permille = 0;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_Stop(RobotL298nDrive *drive)
{
    if ((drive == NULL) || (drive->started == 0U))
        return ROBOT_L298N_BAD_STATE;
    drive->left_command_permille = 0;
    drive->right_command_permille = 0;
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
    assert(adapter.control.control_valid == 0U);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 0);
    assert(adapter.control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 0);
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
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] == 37);
    assert(control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] == 337);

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


static void test_motion_platform_ops_bridge_is_fail_closed(void)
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

    /* Stop request is not a physical stopped-state assertion. */
    assert(ops->read_feedback(&adapter, &motion_feedback) ==
           ROBOT_MOTION_PLATFORM_OK);
    assert(motion_feedback.stopped == 0U);
    assert(motion_feedback.platform_ready == 0U);
    assert(motion_feedback.interlocks_ok == 0U);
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

int main(void)
{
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
    test_motion_platform_ops_bridge_is_fail_closed();
    test_invalid_configuration_and_arguments();
    puts("ROBOT STM32 VACUUM PLATFORM ADAPTER tests: PASS");
    return 0;
}
