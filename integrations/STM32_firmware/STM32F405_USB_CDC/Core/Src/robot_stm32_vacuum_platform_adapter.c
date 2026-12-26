#include "robot_stm32_vacuum_platform_adapter.h"

#include "tim.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

void RobotStm32VacuumPlatformAdapter_SetDiagnosticObserver(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotMotionDiagnosticObserverFn observer,
    void *context)
{
    if (adapter == NULL)
        return;
    adapter->diagnostic_observer = observer;
    adapter->diagnostic_observer_context = context;
}

static int8_t sign_i32(int32_t value)
{
    return (value > 0) ? 1 : ((value < 0) ? -1 : 0);
}

static void invalidate_control_output(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    adapter->control.control_valid = 0U;
    adapter->control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 0;
    adapter->control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 0;
    RobotDifferentialDrive_ResetWheel(
        &adapter->pi_state[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotDifferentialDrive_ResetWheel(
        &adapter->pi_state[ROBOT_WHEEL_ENCODER_RIGHT]);
    adapter->pi_clock_valid = 0U;
}

static uint8_t wheel_id_is_valid(RobotWheelEncoderId wheel)
{
    return ((wheel == ROBOT_WHEEL_ENCODER_LEFT) ||
            (wheel == ROBOT_WHEEL_ENCODER_RIGHT)) ? 1U : 0U;
}

uint8_t RobotStm32VacuumPlatformAdapter_Init(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoder *encoder,
    const RobotStm32VacuumPlatformAdapterConfig *config)
{
    RobotWheelSpeedInput validation_input;
    RobotWheelSpeedEstimate validation_output;
    RobotDifferentialDriveWheelState validation_pi_state = {0};
    int16_t validation_duty = 0;
    int32_t validation_left_target = 0;
    int32_t validation_right_target = 0;
    uint8_t wheel;

    if (adapter == NULL)
        return 0U;

    /* Never erase an attached/started driver by re-initializing its owner. */
    if (adapter->initialized != 0U)
        return 0U;

    (void)memset(adapter, 0, sizeof(*adapter));

    if ((encoder == NULL) || (config == NULL) ||
        (encoder->initialized == 0U) || (encoder->capture_active == 0U) ||
        (config->differential_drive.max_update_interval_us == 0U) ||
        (config->differential_drive.max_update_interval_us >
         (uint32_t)INT32_MAX))
        return 0U;

    (void)memset(&validation_input, 0, sizeof(validation_input));
    validation_input.capture_active = 1U;

    if ((RobotDifferentialDrive_ComputeWheelTargets(
             &config->differential_drive, 0, 0,
             &validation_left_target, &validation_right_target) == 0U) ||
        (RobotDifferentialDrive_UpdateWheelPI(
             &config->differential_drive, &validation_pi_state,
             0, 0, 1U, &validation_duty) == 0U))
        return 0U;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        if ((RobotWheelStopQualifier_ValidateConfig(
                 &config->stop[wheel]) == 0U) ||
            (RobotWheelStartupAcquisition_ValidateConfig(
                 &config->startup[wheel]) == 0U) ||
            (config->startup[wheel].startup_duty_permille >
             config->differential_drive.max_pwm_permille) ||
            (RobotWheelSpeedEstimator_Estimate(
                &config->wheel[wheel],
                &validation_input,
                0U,
                0,
                &validation_output) == 0U))
            return 0U;
    }

    adapter->encoder = encoder;
    adapter->config = *config;
    RobotWheelDirectionTracker_Init(
        &adapter->direction[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotWheelDirectionTracker_Init(
        &adapter->direction[ROBOT_WHEEL_ENCODER_RIGHT]);
    RobotWheelOutputSequencer_Init(
        &adapter->output_sequence[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotWheelOutputSequencer_Init(
        &adapter->output_sequence[ROBOT_WHEEL_ENCODER_RIGHT]);
    (void)memset(adapter->stop_qualifier, 0, sizeof(adapter->stop_qualifier));
    adapter->initialized = 1U;
    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(
    RobotStm32VacuumPlatformAdapter *adapter,
    uint16_t left_permille, uint16_t right_permille)
{
    RobotWheelStartupAcquisitionConfig candidate[2];
    const uint16_t requested[2] = {left_permille, right_permille};
    uint8_t wheel;
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (left_permille > adapter->config.differential_drive.max_pwm_permille) ||
        (right_permille > adapter->config.differential_drive.max_pwm_permille) ||
        (adapter->output_fault != 0U) || (adapter->traction_fault_latched != 0U) ||
        (adapter->active_mask != 0U))
        return 0U;
    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        candidate[wheel] = adapter->config.startup[wheel];
        candidate[wheel].startup_duty_permille = requested[wheel];
        if ((adapter->wheel_mode[wheel] != WHEEL_CONTROL_INACTIVE) ||
            (adapter->startup_acquisition[wheel].status != ROBOT_WHEEL_STARTUP_IDLE) ||
            (adapter->startup_baseline_pending[wheel] != 0U) ||
            (adapter->managed_target_mm_s[wheel] != 0) ||
            (adapter->control.target_wheel_speed_mm_s[wheel] != 0) ||
            (adapter->control.wheel_duty_permille[wheel] != 0) ||
            (RobotWheelStartupAcquisition_ValidateConfig(&candidate[wheel]) == 0U))
            return 0U;
    }
    if (adapter->drive != NULL)
    {
        if ((adapter->drive->left_command_permille != 0) ||
            (adapter->drive->right_command_permille != 0) ||
            (adapter->drive->left_prepared_direction != 0) ||
            (adapter->drive->right_prepared_direction != 0))
            return 0U;
    }
    adapter->config.startup[ROBOT_WHEEL_ENCODER_LEFT].startup_duty_permille = left_permille;
    adapter->config.startup[ROBOT_WHEEL_ENCODER_RIGHT].startup_duty_permille = right_permille;
    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_ResetStartupDutyPermille(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE >
         adapter->config.differential_drive.max_pwm_permille))
        return 0U;
    adapter->config.startup[ROBOT_WHEEL_ENCODER_LEFT].startup_duty_permille =
        ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE;
    adapter->config.startup[ROBOT_WHEEL_ENCODER_RIGHT].startup_duty_permille =
        ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE;
    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderId wheel,
    int8_t applied_direction,
    uint32_t now_us)
{
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (wheel_id_is_valid(wheel) == 0U))
        return 0U;

    return RobotWheelDirectionTracker_SetAppliedDirection(
        &adapter->direction[wheel], applied_direction, now_us);
}

uint8_t RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    RobotWheelEncoderSnapshot snapshot;
    RobotStm32VacuumPlatformFeedback next_feedback;
    uint8_t wheel;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->encoder == NULL))
        return 0U;

    (void)memset(&snapshot, 0, sizeof(snapshot));
    (void)memset(&next_feedback, 0, sizeof(next_feedback));

    if (RobotWheelEncoder_GetSnapshot(adapter->encoder, &snapshot) == 0U)
    {
        (void)memset(&adapter->feedback, 0, sizeof(adapter->feedback));
        invalidate_control_output(adapter);
        return 0U;
    }

    next_feedback.sampled_at_us = snapshot.snapshot_timestamp_us;
    next_feedback.snapshot_valid = 1U;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        RobotWheelSpeedInput input;
        int8_t stable_direction;

        input.pulse_count = snapshot.pulse_count[wheel];
        input.pulse_period_us = snapshot.pulse_period_us[wheel];
        input.last_edge_timestamp_us =
            snapshot.last_edge_timestamp_us[wheel];
        input.edge_seen = snapshot.edge_seen[wheel];
        input.capture_active = snapshot.capture_active;

        stable_direction =
            RobotWheelDirectionTracker_GetStableDirection(
                &adapter->direction[wheel],
                input.last_edge_timestamp_us,
                input.pulse_period_us);

        if (RobotWheelSpeedEstimator_Estimate(
                &adapter->config.wheel[wheel],
                &input,
                snapshot.snapshot_timestamp_us,
                stable_direction,
                &next_feedback.wheel[wheel]) == 0U)
        {
            (void)memset(&adapter->feedback, 0, sizeof(adapter->feedback));
            invalidate_control_output(adapter);
            return 0U;
        }

        if (next_feedback.wheel[wheel].status == ROBOT_WHEEL_SPEED_VALID)
        {
            next_feedback.valid_mask |=
                (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
                ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
                ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
        }
    }

    next_feedback.feedback_valid =
        (next_feedback.valid_mask == ROBOT_STM32_VACUUM_WHEELS_VALID) ?
        1U : 0U;

    /*
     * Complete-pair validity belongs to odometry. Traction validity is
     * conditional on the currently active target set: an inactive wheel
     * without encoder edges must not reset the other wheel's PI state/output.
     * The traction service re-evaluates this mask after any target change and
     * owns post-handoff loss/fault handling.
     */
    next_feedback.active_mask = adapter->active_mask;
    if (adapter->active_mask != 0U)
    {
        uint8_t active_feedback_valid = 1U;
        if (((adapter->active_mask & ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID) != 0U) &&
            ((next_feedback.valid_mask & ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID) == 0U))
            active_feedback_valid = 0U;
        if (((adapter->active_mask & ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID) != 0U) &&
            ((next_feedback.valid_mask & ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID) == 0U))
            active_feedback_valid = 0U;
        next_feedback.control_valid = active_feedback_valid;
    }

    /* Publish estimates atomically; do not gate traction on complete-pair odometry. */
    adapter->feedback = next_feedback;
    return 1U;
}


uint8_t RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
    RobotStm32VacuumPlatformAdapter *adapter,
    int32_t linear_velocity_mm_s,
    int32_t angular_velocity_mrad_s)
{
    int32_t left_target;
    int32_t right_target;
    int32_t previous_left;
    int32_t previous_right;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->traction_fault_latched != 0U) ||
        (adapter->output_fault != 0U))
        return 0U;

    if (RobotDifferentialDrive_ComputeWheelTargets(
            &adapter->config.differential_drive,
            linear_velocity_mm_s,
            angular_velocity_mrad_s,
            &left_target,
            &right_target) == 0U)
        return 0U;

    previous_left = adapter->control.target_wheel_speed_mm_s[
        ROBOT_WHEEL_ENCODER_LEFT];
    previous_right = adapter->control.target_wheel_speed_mm_s[
        ROBOT_WHEEL_ENCODER_RIGHT];

    if (sign_i32(previous_left) != sign_i32(left_target))
        RobotDifferentialDrive_ResetWheel(
            &adapter->pi_state[ROBOT_WHEEL_ENCODER_LEFT]);
    if (sign_i32(previous_right) != sign_i32(right_target))
        RobotDifferentialDrive_ResetWheel(
            &adapter->pi_state[ROBOT_WHEEL_ENCODER_RIGHT]);

    adapter->control.requested_linear_velocity_mm_s = linear_velocity_mm_s;
    adapter->control.requested_angular_velocity_mrad_s = angular_velocity_mrad_s;
    adapter->control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_LEFT] =
        left_target;
    adapter->control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] =
        right_target;
    /* Preserve applied output/time origin across same-direction setpoint changes. */
    adapter->control.target_valid = 1U;
    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_UpdateWheelControl(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    uint32_t now_us;
    uint32_t elapsed_us;
    uint8_t active_mask = 0U;
    uint8_t wheel;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->control.target_valid == 0U))
        return 0U;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        if (adapter->control.target_wheel_speed_mm_s[wheel] != 0)
            active_mask |= (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
                ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
                ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
        else
        {
            adapter->control.wheel_duty_permille[wheel] = 0;
            RobotDifferentialDrive_ResetWheel(&adapter->pi_state[wheel]);
        }
    }

    adapter->control.active_mask = active_mask;
    adapter->feedback.active_mask = active_mask;
    adapter->control.control_valid = 0U;
    adapter->feedback.control_valid = 0U;

    if (adapter->feedback.snapshot_valid == 0U)
    {
        invalidate_control_output(adapter);
        return 0U;
    }

    /* No active wheel means no PI feedback requirement and no output. */
    if (active_mask == 0U)
    {
        adapter->pi_clock_valid = 0U;
        return 1U;
    }

    /*
     * Only wheels with nonzero targets participate in traction feedback
     * gating. feedback_valid remains the separate complete-pair odometry flag.
     */
    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
            ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;

        if (((active_mask & bit) != 0U) &&
            (adapter->feedback.wheel[wheel].status != ROBOT_WHEEL_SPEED_VALID))
        {
            invalidate_control_output(adapter);
            adapter->feedback.active_mask = active_mask;
            return 0U;
        }
    }
    adapter->feedback.control_valid = 1U;

    now_us = adapter->feedback.sampled_at_us;
    if (adapter->pi_clock_valid == 0U)
    {
        adapter->last_pi_update_us = now_us;
        adapter->pi_clock_valid = 1U;
        return 0U;
    }

    elapsed_us = now_us - adapter->last_pi_update_us;
    adapter->last_pi_update_us = now_us;

    if ((elapsed_us == 0U) ||
        (elapsed_us > adapter->config.differential_drive.max_update_interval_us))
    {
        RobotDifferentialDrive_ResetWheel(
            &adapter->pi_state[ROBOT_WHEEL_ENCODER_LEFT]);
        RobotDifferentialDrive_ResetWheel(
            &adapter->pi_state[ROBOT_WHEEL_ENCODER_RIGHT]);
        return 0U;
    }

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
            ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
        int16_t duty = 0;

        if ((active_mask & bit) == 0U)
            continue;

        if (RobotDifferentialDrive_UpdateWheelPI(
                &adapter->config.differential_drive,
                &adapter->pi_state[wheel],
                adapter->control.target_wheel_speed_mm_s[wheel],
                adapter->feedback.wheel[wheel].signed_speed_mm_s,
                elapsed_us,
                &duty) == 0U)
        {
            invalidate_control_output(adapter);
            adapter->feedback.active_mask = active_mask;
            adapter->feedback.control_valid = 0U;
            return 0U;
        }
        adapter->control.wheel_duty_permille[wheel] = duty;
    }

    adapter->control.updated_at_us = now_us;
    adapter->control.control_valid = 1U;
    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_GetControlOutput(
    const RobotStm32VacuumPlatformAdapter *adapter,
    RobotStm32VacuumPlatformControlOutput *out_control)
{
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (out_control == NULL) || (adapter->control.target_valid == 0U))
        return 0U;

    *out_control = adapter->control;
    return 1U;
}


uint8_t RobotStm32VacuumPlatformAdapter_AttachDrive(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotL298nDrive *drive,
    uint32_t reversal_deadtime_us)
{
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->drive_attached != 0U) || (adapter->output_fault != 0U) ||
        (adapter->traction_fault_latched != 0U) || (drive == NULL) || (drive->initialized == 0U) ||
        (drive->started != 0U) ||
        (reversal_deadtime_us == 0U) ||
        (reversal_deadtime_us > (uint32_t)INT32_MAX))
        return 0U;

    adapter->drive = drive;
    adapter->reversal_deadtime_us = reversal_deadtime_us;
    adapter->drive_attached = 1U;
    adapter->drive_started = 0U;
    RobotWheelOutputSequencer_Init(
        &adapter->output_sequence[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotWheelOutputSequencer_Init(
        &adapter->output_sequence[ROBOT_WHEEL_ENCODER_RIGHT]);
    (void)memset(adapter->stop_qualifier, 0, sizeof(adapter->stop_qualifier));
    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_StartDrive(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->drive_attached == 0U) || (adapter->drive == NULL) ||
        (adapter->output_fault != 0U) ||
        (adapter->traction_fault_latched != 0U))
        return 0U;

    if (adapter->drive_started != 0U)
        return 1U;

    if (RobotL298nDrive_StartZero(adapter->drive) != ROBOT_L298N_OK)
    {
        adapter->output_fault = 1U;
        return 0U;
    }

    adapter->drive_started = 1U;
    return 1U;
}

static uint32_t adapter_now_us(void)
{
    return __HAL_TIM_GET_COUNTER(&htim2);
}

static void adapter_latch_output_fault(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    uint32_t now_us;

    adapter->output_fault = 1U;
    invalidate_control_output(adapter);

    if ((adapter->drive_started != 0U) &&
        (RobotL298nDrive_Stop(adapter->drive) == ROBOT_L298N_OK))
    {
        now_us = adapter_now_us();
        (void)RobotWheelOutputSequencer_ConfirmCoast(
            &adapter->output_sequence[ROBOT_WHEEL_ENCODER_LEFT], now_us);
        (void)RobotWheelOutputSequencer_ConfirmCoast(
            &adapter->output_sequence[ROBOT_WHEEL_ENCODER_RIGHT], now_us);
        (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
            adapter, ROBOT_WHEEL_ENCODER_LEFT, 0, now_us);
        (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
            adapter, ROBOT_WHEEL_ENCODER_RIGHT, 0, now_us);
    }
}


static uint8_t adapter_wheel_quiet_qualified(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderId wheel,
    const RobotWheelEncoderSnapshot *snapshot)
{
    RobotWheelStopQualifier *qualifier = &adapter->stop_qualifier[wheel];
    RobotWheelOutputSequencer *sequence = &adapter->output_sequence[wheel];
    RobotWheelStopQualifierStatus status;

    if ((sequence->ever_applied == 0U) ||
        (sequence->applied_direction != 0) ||
        (sequence->coast_timestamp_valid == 0U))
        return 0U;

    if (snapshot == NULL)
    {
        qualifier->armed = 0U;
        qualifier->status = ROBOT_WHEEL_STOP_UNKNOWN;
        return 0U;
    }

    if (qualifier->armed == 0U)
    {
        if (RobotWheelStopQualifier_BeginCoast(
                qualifier, &adapter->config.stop[wheel],
                snapshot, wheel) == 0U)
            return 0U;
    }

    status = RobotWheelStopQualifier_Update(qualifier, snapshot, wheel);
    return (status == ROBOT_WHEEL_STOP_QUIET) ? 1U : 0U;
}

uint8_t RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    uint8_t wheel;
    uint32_t now_us;
    RobotWheelEncoderSnapshot encoder_snapshot;
    uint8_t encoder_snapshot_valid;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->drive_attached == 0U) || (adapter->drive_started == 0U) ||
        (adapter->drive == NULL) || (adapter->output_fault != 0U) ||
        (adapter->traction_fault_latched != 0U))
        return 0U;

    now_us = adapter_now_us();
    (void)memset(&encoder_snapshot, 0, sizeof(encoder_snapshot));
    encoder_snapshot_valid = RobotWheelEncoder_GetSnapshot(
        adapter->encoder, &encoder_snapshot);

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        int16_t requested_duty = 0;
        int16_t command = 0;
        RobotWheelOutputAction action;
        RobotL298nWheel drive_wheel =
            (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_L298N_WHEEL_LEFT : ROBOT_L298N_WHEEL_RIGHT;
        RobotL298nStatus status;
        uint8_t quiet_qualified = adapter_wheel_quiet_qualified(
            adapter, (RobotWheelEncoderId)wheel,
            (encoder_snapshot_valid != 0U) ? &encoder_snapshot : NULL);

        if ((adapter->control.control_valid != 0U) &&
            ((now_us - adapter->control.updated_at_us) <=
             adapter->config.differential_drive.max_update_interval_us))
            requested_duty = adapter->control.wheel_duty_permille[wheel];

        action = RobotWheelOutputSequencer_Step(
            &adapter->output_sequence[wheel],
            requested_duty,
            now_us,
            adapter->reversal_deadtime_us,
            quiet_qualified,
            &command);

        if (action == ROBOT_WHEEL_OUTPUT_INVALID)
        {
            adapter_latch_output_fault(adapter);
            return 0U;
        }
        else if (action == ROBOT_WHEEL_OUTPUT_COAST)
        {
            status = RobotL298nDrive_Coast(adapter->drive, drive_wheel);
            if (status != ROBOT_L298N_OK)
            {
                adapter_latch_output_fault(adapter);
                return 0U;
            }

            now_us = adapter_now_us();
            (void)memset(&adapter->stop_qualifier[wheel], 0,
                         sizeof(adapter->stop_qualifier[wheel]));
            (void)RobotWheelOutputSequencer_ConfirmCoast(
                &adapter->output_sequence[wheel], now_us);
            (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
                adapter, (RobotWheelEncoderId)wheel, 0, now_us);
        }
        else if (action == ROBOT_WHEEL_OUTPUT_APPLY)
        {
            int8_t direction = (command < 0) ? -1 : 1;

            /*
             * Direction is established at zero duty first. Record the new
             * direction epoch before any nonzero PWM can be applied.
             */
            int8_t prepared_direction =
                (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
                adapter->drive->left_prepared_direction :
                adapter->drive->right_prepared_direction;

            if (prepared_direction != direction)
            {
                status = RobotL298nDrive_PrepareDirection(
                    adapter->drive, drive_wheel, direction);
                now_us = adapter_now_us();
                if ((status != ROBOT_L298N_OK) ||
                    (RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
                         adapter, (RobotWheelEncoderId)wheel,
                         direction, now_us) == 0U))
                {
                    adapter_latch_output_fault(adapter);
                    return 0U;
                }
            }

            status = RobotL298nDrive_SetWheel(
                adapter->drive, drive_wheel, command);
            now_us = adapter_now_us();

            if (status == ROBOT_L298N_OK)
            {
                (void)memset(&adapter->stop_qualifier[wheel], 0,
                             sizeof(adapter->stop_qualifier[wheel]));
                if (RobotWheelOutputSequencer_ConfirmApplied(
                        &adapter->output_sequence[wheel], direction) == 0U)
                {
                    adapter_latch_output_fault(adapter);
                    return 0U;
                }
            }
            else if (status == ROBOT_L298N_DIRECTION_CHANGE_REQUIRED)
            {
                (void)memset(&adapter->stop_qualifier[wheel], 0,
                             sizeof(adapter->stop_qualifier[wheel]));
                (void)RobotWheelOutputSequencer_ConfirmCoast(
                    &adapter->output_sequence[wheel], now_us);
                (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
                    adapter, (RobotWheelEncoderId)wheel, 0, now_us);
            }
            else
            {
                adapter_latch_output_fault(adapter);
                return 0U;
            }
        }
        else if ((action != ROBOT_WHEEL_OUTPUT_WAIT) &&
                 (action != ROBOT_WHEEL_OUTPUT_HOLD))
        {
            adapter_latch_output_fault(adapter);
            return 0U;
        }
    }

    return 1U;
}

uint8_t RobotStm32VacuumPlatformAdapter_GetOutputFault(
    const RobotStm32VacuumPlatformAdapter *adapter)
{
    return ((adapter != NULL) && (adapter->initialized != 0U)) ?
           (uint8_t)((adapter->output_fault != 0U) ||
                     (adapter->traction_fault_latched != 0U)) : 1U;
}


RobotMotionPlatformResult
RobotStm32VacuumPlatformAdapter_ReadMotionFeedback(
    void *context,
    RobotMotionPlatformFeedback *out_feedback)
{
    RobotStm32VacuumPlatformAdapter *adapter =
        (RobotStm32VacuumPlatformAdapter *)context;
    RobotStm32VacuumPlatformFeedback wheel_feedback;
    RobotWheelEncoderSnapshot snapshot;
    uint8_t left_stopped;
    uint8_t right_stopped;
    int64_t linear_sum;
    int64_t angular_numerator;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (out_feedback == NULL))
        return ROBOT_MOTION_PLATFORM_ERROR;

    if ((adapter->output_fault != 0U) ||
        (adapter->traction_fault_latched != 0U))
        return ROBOT_MOTION_PLATFORM_ERROR;

    if ((RobotStm32VacuumPlatformAdapter_GetFeedback(
             adapter, &wheel_feedback) == 0U) ||
        (RobotWheelEncoder_GetSnapshot(adapter->encoder, &snapshot) == 0U))
        return ROBOT_MOTION_PLATFORM_BUSY;

    (void)memset(out_feedback, 0, sizeof(*out_feedback));
    /*
     * For ARM and controller liveness, feedback_valid means a coherent,
     * live capture snapshot. Per-wheel speed validity remains separately
     * represented in wheel_feedback and gates the PI service.
     */
    out_feedback->feedback_valid = wheel_feedback.snapshot_valid;
    if (wheel_feedback.feedback_valid != 0U)
    {
        linear_sum =
            (int64_t)wheel_feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].signed_speed_mm_s +
            (int64_t)wheel_feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].signed_speed_mm_s;
        angular_numerator =
            ((int64_t)wheel_feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].signed_speed_mm_s -
             (int64_t)wheel_feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].signed_speed_mm_s) *
            1000LL;

        if (adapter->config.differential_drive.track_width_mm == 0U)
            return ROBOT_MOTION_PLATFORM_ERROR;

        linear_sum /= 2LL;
        angular_numerator /=
            (int64_t)adapter->config.differential_drive.track_width_mm;

        if ((linear_sum > INT32_MAX) || (linear_sum < INT32_MIN) ||
            (angular_numerator > INT32_MAX) ||
            (angular_numerator < INT32_MIN))
            return ROBOT_MOTION_PLATFORM_ERROR;

        out_feedback->linear_velocity_mm_s = (int32_t)linear_sum;
        out_feedback->angular_velocity_mrad_s = (int32_t)angular_numerator;
    }

    out_feedback->platform_ready =
        ((adapter->drive_attached != 0U) &&
         (adapter->drive_started != 0U)) ? 1U : 0U;
    out_feedback->interlocks_ok =
        ((out_feedback->platform_ready != 0U) &&
         (adapter->output_fault == 0U) &&
         (adapter->traction_fault_latched == 0U)) ? 1U : 0U;
    if (adapter->drive_started == 0U)
    {
        left_stopped = 0U;
        right_stopped = 0U;
    }
    else
    {
        left_stopped =
            (adapter->output_sequence[ROBOT_WHEEL_ENCODER_LEFT].ever_applied == 0U) ?
            1U : adapter_wheel_quiet_qualified(
                adapter, ROBOT_WHEEL_ENCODER_LEFT, &snapshot);
        right_stopped =
            (adapter->output_sequence[ROBOT_WHEEL_ENCODER_RIGHT].ever_applied == 0U) ?
            1U : adapter_wheel_quiet_qualified(
                adapter, ROBOT_WHEEL_ENCODER_RIGHT, &snapshot);
    }
    out_feedback->stopped =
        ((left_stopped != 0U) && (right_stopped != 0U)) ? 1U : 0U;
    out_feedback->fault_flags = 0U;
    return ROBOT_MOTION_PLATFORM_OK;
}

RobotMotionPlatformResult
RobotStm32VacuumPlatformAdapter_ApplyBodyVelocity(
    void *context,
    int32_t linear_velocity_mm_s,
    int32_t angular_velocity_mrad_s)
{
    RobotStm32VacuumPlatformAdapter *adapter =
        (RobotStm32VacuumPlatformAdapter *)context;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->output_fault != 0U))
        return ROBOT_MOTION_PLATFORM_ERROR;

    return (RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
                adapter,
                linear_velocity_mm_s,
                angular_velocity_mrad_s) != 0U) ?
           ROBOT_MOTION_PLATFORM_OK : ROBOT_MOTION_PLATFORM_ERROR;
}

RobotMotionPlatformResult
RobotStm32VacuumPlatformAdapter_RequestStop(void *context)
{
    RobotStm32VacuumPlatformAdapter *adapter =
        (RobotStm32VacuumPlatformAdapter *)context;

    if (adapter == NULL)
        return ROBOT_MOTION_PLATFORM_ERROR;

    /*
     * Before adapter commissioning no drive can have been attached or started.
     * Treat STOP as a successful no-output safe-state request; do not make P0
     * depend on an adapter that is deliberately still fail-closed.
     */
    if (adapter->initialized == 0U)
        return ROBOT_MOTION_PLATFORM_OK;

    adapter->control.requested_linear_velocity_mm_s = 0;
    adapter->control.requested_angular_velocity_mrad_s = 0;
    adapter->control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_LEFT] = 0;
    adapter->control.target_wheel_speed_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] = 0;
    adapter->control.target_valid = 1U;
    invalidate_control_output(adapter);
    adapter->managed_target_mm_s[ROBOT_WHEEL_ENCODER_LEFT] = 0;
    adapter->managed_target_mm_s[ROBOT_WHEEL_ENCODER_RIGHT] = 0;
    adapter->wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] = WHEEL_CONTROL_INACTIVE;
    adapter->wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] = WHEEL_CONTROL_INACTIVE;
    adapter->startup_baseline_pending[ROBOT_WHEEL_ENCODER_LEFT] = 0U;
    adapter->startup_baseline_pending[ROBOT_WHEEL_ENCODER_RIGHT] = 0U;
    RobotWheelStartupAcquisition_Cancel(
        &adapter->startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotWheelStartupAcquisition_Cancel(
        &adapter->startup_acquisition[ROBOT_WHEEL_ENCODER_RIGHT]);
    adapter->active_mask = 0U;
    adapter->handoff_complete = 0U;
    adapter->service_clock_valid = 0U;

    if (adapter->drive_started == 0U)
        return ROBOT_MOTION_PLATFORM_OK;

    if (RobotL298nDrive_Stop(adapter->drive) != ROBOT_L298N_OK)
    {
        adapter_latch_output_fault(adapter);
        return ROBOT_MOTION_PLATFORM_ERROR;
    }

    {
        uint32_t now_us = adapter_now_us();
        (void)RobotWheelOutputSequencer_ConfirmCoast(
            &adapter->output_sequence[ROBOT_WHEEL_ENCODER_LEFT], now_us);
        (void)RobotWheelOutputSequencer_ConfirmCoast(
            &adapter->output_sequence[ROBOT_WHEEL_ENCODER_RIGHT], now_us);
        (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
            adapter, ROBOT_WHEEL_ENCODER_LEFT, 0, now_us);
        (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
            adapter, ROBOT_WHEEL_ENCODER_RIGHT, 0, now_us);
    }
    return ROBOT_MOTION_PLATFORM_OK;
}

const RobotMotionPlatformOps *
RobotStm32VacuumPlatformAdapter_GetMotionPlatformOps(void)
{
    static const RobotMotionPlatformOps platform_ops =
    {
        RobotStm32VacuumPlatformAdapter_ReadMotionFeedback,
        RobotStm32VacuumPlatformAdapter_ApplyBodyVelocity,
        RobotStm32VacuumPlatformAdapter_RequestStop
    };

    return &platform_ops;
}

uint8_t RobotStm32VacuumPlatformAdapter_GetFeedback(
    const RobotStm32VacuumPlatformAdapter *adapter,
    RobotStm32VacuumPlatformFeedback *out_feedback)
{
    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (out_feedback == NULL) ||
        (adapter->feedback.snapshot_valid == 0U))
        return 0U;

    *out_feedback = adapter->feedback;
    return 1U;
}
