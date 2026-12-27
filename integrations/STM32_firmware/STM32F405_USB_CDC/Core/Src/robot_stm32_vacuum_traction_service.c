#include "robot_stm32_vacuum_platform_adapter.h"
#include "robot_motion_diagnostic_v1.h"

#include "tim.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

static int8_t sign_i32(int32_t value)
{
    return (value > 0) ? 1 : ((value < 0) ? -1 : 0);
}

static RobotL298nWheel drive_wheel(RobotWheelEncoderId wheel)
{
    return (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
           ROBOT_L298N_WHEEL_LEFT : ROBOT_L298N_WHEEL_RIGHT;
}

static int16_t drive_command(
    const RobotL298nDrive *drive,
    RobotWheelEncoderId wheel)
{
    return (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
           drive->left_command_permille : drive->right_command_permille;
}

static int8_t prepared_direction(
    const RobotL298nDrive *drive,
    RobotWheelEncoderId wheel)
{
    return (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
           drive->left_prepared_direction :
           drive->right_prepared_direction;
}

static void clear_wheel_startup(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderId wheel)
{
    RobotWheelStartupAcquisition_Cancel(
        &adapter->startup_acquisition[wheel]);
    adapter->startup_baseline_pending[wheel] = 0U;
    adapter->startup_output_logged[wheel] = 0U;
}

static uint32_t pack_fault_wheel_state(
    const RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderId wheel)
{
    uint32_t period_10us =
        adapter->feedback.wheel[wheel].pulse_period_us / 10U;
    int16_t applied_duty = adapter->control.wheel_duty_permille[wheel];
    if ((adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP) &&
        (adapter->drive != NULL))
        applied_duty = drive_command(adapter->drive, wheel);
    if (period_10us > 0xFFFFU)
        period_10us = 0xFFFFU;
    return (uint32_t)(uint16_t)applied_duty | (period_10us << 16);
}

static uint32_t pack_fault_metadata(
    const RobotStm32VacuumPlatformAdapter *adapter,
    uint8_t failing_wheel)
{
    uint32_t wheel_code =
        (failing_wheel <= ROBOT_WHEEL_ENCODER_RIGHT) ?
        (uint32_t)failing_wheel : 2U;
    return wheel_code |
        (((uint32_t)adapter->startup_acquisition[ROBOT_WHEEL_ENCODER_LEFT].status & 0x07U) << 2) |
        (((uint32_t)adapter->startup_acquisition[ROBOT_WHEEL_ENCODER_RIGHT].status & 0x07U) << 5) |
        (((uint32_t)adapter->wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] & 0x03U) << 8) |
        (((uint32_t)adapter->wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] & 0x03U) << 10) |
        (((uint32_t)adapter->feedback.wheel[ROBOT_WHEEL_ENCODER_LEFT].status & 0x07U) << 12) |
        (((uint32_t)adapter->feedback.wheel[ROBOT_WHEEL_ENCODER_RIGHT].status & 0x07U) << 15);
}

static void latch_traction_fault(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotStm32TractionFaultCause cause,
    uint8_t failing_wheel)
{
    uint32_t now_us;

    if ((adapter == NULL) || (adapter->traction_fault_latched != 0U))
        return;

    /* Preserve the causal state before the existing fail-closed reset path. */
    now_us = __HAL_TIM_GET_COUNTER(&htim2);
    if (adapter->diagnostic_observer != NULL)
    {
        adapter->diagnostic_observer(
            adapter->diagnostic_observer_context, now_us,
            ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT,
            0U, 0xFFFFFFFFUL, (int32_t)cause,
            (int32_t)pack_fault_metadata(adapter, failing_wheel),
            pack_fault_wheel_state(adapter, ROBOT_WHEEL_ENCODER_LEFT),
            pack_fault_wheel_state(adapter, ROBOT_WHEEL_ENCODER_RIGHT));
    }

    adapter->traction_fault_latched = 1U;
    adapter->control.control_valid = 0U;
    adapter->control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] = 0;
    adapter->control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] = 0;
    adapter->feedback.control_valid = 0U;
    adapter->wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] = WHEEL_CONTROL_FAULT;
    adapter->wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] = WHEEL_CONTROL_FAULT;
    clear_wheel_startup(adapter, ROBOT_WHEEL_ENCODER_LEFT);
    clear_wheel_startup(adapter, ROBOT_WHEEL_ENCODER_RIGHT);
    RobotDifferentialDrive_ResetWheel(
        &adapter->pi_state[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotDifferentialDrive_ResetWheel(
        &adapter->pi_state[ROBOT_WHEEL_ENCODER_RIGHT]);
    adapter->pi_clock_valid = 0U;

    if ((adapter->drive_started != 0U) && (adapter->drive != NULL))
    {
        if (RobotL298nDrive_Stop(adapter->drive) != ROBOT_L298N_OK)
        {
            adapter->output_fault = 1U;
            return;
        }

        now_us = __HAL_TIM_GET_COUNTER(&htim2);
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

static uint8_t read_feedback_snapshot(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderSnapshot *snapshot)
{
    RobotStm32VacuumPlatformFeedback next;
    uint8_t wheel;

    (void)memset(snapshot, 0, sizeof(*snapshot));
    (void)memset(&next, 0, sizeof(next));

    if ((RobotWheelEncoder_GetSnapshot(adapter->encoder, snapshot) == 0U) ||
        (snapshot->capture_active == 0U))
    {
        (void)memset(&adapter->feedback, 0, sizeof(adapter->feedback));
        return 0U;
    }

    next.sampled_at_us = snapshot->snapshot_timestamp_us;
    next.snapshot_valid = 1U;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        RobotWheelSpeedInput input;
        int8_t stable_direction;

        input.pulse_count = snapshot->pulse_count[wheel];
        input.pulse_period_us = snapshot->pulse_period_us[wheel];
        input.last_edge_timestamp_us =
            snapshot->last_edge_timestamp_us[wheel];
        input.edge_seen = snapshot->edge_seen[wheel];
        input.capture_active = snapshot->capture_active;

        stable_direction = RobotWheelDirectionTracker_GetStableDirection(
            &adapter->direction[wheel],
            input.last_edge_timestamp_us,
            input.pulse_period_us);

        if (RobotWheelSpeedEstimator_Estimate(
                &adapter->config.wheel[wheel],
                &input,
                snapshot->snapshot_timestamp_us,
                stable_direction,
                &next.wheel[wheel]) == 0U)
        {
            (void)memset(&adapter->feedback, 0, sizeof(adapter->feedback));
            return 0U;
        }

        if (next.wheel[wheel].status == ROBOT_WHEEL_SPEED_VALID)
        {
            next.valid_mask |= (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
                ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
                ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
        }
    }

    next.feedback_valid =
        (next.valid_mask == ROBOT_STM32_VACUUM_WHEELS_VALID) ? 1U : 0U;
    adapter->feedback = next;
    return 1U;
}

static uint8_t wheel_quiet_qualified(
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

    if (qualifier->armed == 0U)
    {
        if (RobotWheelStopQualifier_BeginCoast(
                qualifier, &adapter->config.stop[wheel],
                snapshot, wheel) == 0U)
            return 0U;
    }

    status = RobotWheelStopQualifier_Update(
        qualifier, snapshot, wheel);
    return (status == ROBOT_WHEEL_STOP_QUIET) ? 1U : 0U;
}

static uint8_t all_active_wheels_ready(
    const RobotStm32VacuumPlatformAdapter *adapter,
    uint8_t active_mask)
{
    uint8_t wheel;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
            ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;

        if ((active_mask & bit) == 0U)
            continue;

        if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP)
        {
            if ((adapter->startup_acquisition[wheel].status !=
                 ROBOT_WHEEL_STARTUP_READY) ||
                (adapter->feedback.wheel[wheel].status !=
                 ROBOT_WHEEL_SPEED_VALID))
                return 0U;
        }
        else if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_CLOSED_LOOP)
        {
            if (adapter->feedback.wheel[wheel].status !=
                ROBOT_WHEEL_SPEED_VALID)
                return 0U;
        }
        else
        {
            return 0U;
        }
    }

    return (active_mask != 0U) ? 1U : 0U;
}

static uint8_t perform_shared_handoff(
    RobotStm32VacuumPlatformAdapter *adapter,
    uint8_t active_mask)
{
    uint8_t wheel;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
            ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
        int32_t target;
        int16_t applied;

        if ((active_mask & bit) == 0U)
            continue;

        target = adapter->control.target_wheel_speed_mm_s[wheel];
        applied = drive_command(adapter->drive, (RobotWheelEncoderId)wheel);

        /*
         * A wheel still in STARTUP is entering closed loop now and must be
         * tracked against the startup duty actually applied to its bridge.
         * A peer already in CLOSED_LOOP was tracked before this temporary
         * shared-gate pause; preserve its integral state and resume it on the
         * next PI tick instead of trying to re-track a changed setpoint into
         * a possibly unreachable integral value.
         */
        if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP)
        {
            if (RobotDifferentialDrive_TrackWheelPI(
                    &adapter->config.differential_drive,
                    &adapter->pi_state[wheel],
                    target,
                    adapter->feedback.wheel[wheel].signed_speed_mm_s,
                    applied) == 0U)
                return 0U;
        }
        else if (adapter->wheel_mode[wheel] != WHEEL_CONTROL_CLOSED_LOOP)
        {
            return 0U;
        }
    }

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
            ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;

        if ((active_mask & bit) != 0U)
            adapter->wheel_mode[wheel] = WHEEL_CONTROL_CLOSED_LOOP;
    }

    adapter->handoff_complete = 1U;
    adapter->pi_clock_valid = 1U;
    adapter->last_pi_update_us = adapter->feedback.sampled_at_us;
    adapter->control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_LEFT] =
        adapter->drive->left_command_permille;
    adapter->control.wheel_duty_permille[ROBOT_WHEEL_ENCODER_RIGHT] =
        adapter->drive->right_command_permille;
    adapter->control.control_valid = 1U;
    adapter->control.updated_at_us = adapter->feedback.sampled_at_us;
    return 1U;
}

static uint8_t apply_one_wheel(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderId wheel,
    const RobotWheelEncoderSnapshot *snapshot,
    int16_t requested_duty,
    uint32_t now_us)
{
    RobotWheelOutputSequencer *sequence = &adapter->output_sequence[wheel];
    RobotL298nWheel hw_wheel = drive_wheel(wheel);
    uint8_t quiet = wheel_quiet_qualified(adapter, wheel, snapshot);
    int16_t command = 0;
    RobotWheelOutputAction action;
    RobotL298nStatus status;
    uint8_t startup_begin_pending = 0U;
    uint32_t startup_baseline_pulse_count = 0U;

    /*
     * A direction may have been prepared at zero PWM but not yet energized
     * (the post-prepare baseline is still pending). If STOP/zero target
     * arrives now, explicitly restore both bridge inputs low and clear the
     * unconsumed direction token; sequencer.applied_direction is still zero.
     */
    if ((requested_duty == 0) &&
        (prepared_direction(adapter->drive, wheel) != 0) &&
        (drive_command(adapter->drive, wheel) == 0) &&
        (sequence->applied_direction == 0))
    {
        status = RobotL298nDrive_Coast(adapter->drive, hw_wheel);
        if (status != ROBOT_L298N_OK)
            return 0U;
        now_us = __HAL_TIM_GET_COUNTER(&htim2);
        (void)memset(&adapter->stop_qualifier[wheel], 0,
                     sizeof(adapter->stop_qualifier[wheel]));
        (void)RobotWheelOutputSequencer_ConfirmCoast(sequence, now_us);
        return RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
            adapter, wheel, 0, now_us);
    }

    action = RobotWheelOutputSequencer_Step(
        sequence, requested_duty, now_us,
        adapter->reversal_deadtime_us, quiet, &command);

    if (action == ROBOT_WHEEL_OUTPUT_INVALID)
        return 0U;

    if (action == ROBOT_WHEEL_OUTPUT_COAST)
    {
        status = RobotL298nDrive_Coast(adapter->drive, hw_wheel);
        if (status != ROBOT_L298N_OK)
            return 0U;

        now_us = __HAL_TIM_GET_COUNTER(&htim2);
        (void)memset(&adapter->stop_qualifier[wheel], 0,
                     sizeof(adapter->stop_qualifier[wheel]));
        (void)RobotWheelOutputSequencer_ConfirmCoast(sequence, now_us);
        return RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
            adapter, wheel, 0, now_us);
    }

    if ((action == ROBOT_WHEEL_OUTPUT_WAIT) ||
        (action == ROBOT_WHEEL_OUTPUT_HOLD))
        return 1U;

    if (action != ROBOT_WHEEL_OUTPUT_APPLY)
        return 0U;

    {
        int8_t direction = (command < 0) ? -1 : 1;
        int8_t prepared = prepared_direction(adapter->drive, wheel);

        if (prepared != direction)
        {
            status = RobotL298nDrive_PrepareDirection(
                adapter->drive, hw_wheel, direction);
            now_us = __HAL_TIM_GET_COUNTER(&htim2);
            if ((status != ROBOT_L298N_OK) ||
                (RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
                     adapter, wheel, direction, now_us) == 0U))
                return 0U;

            /*
             * This snapshot predates direction preparation. Capture a new
             * atomic encoder baseline on the next service call before PWM.
             */
            adapter->startup_baseline_pending[wheel] = 1U;
            return 1U;
        }

        if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP)
        {
            if (adapter->startup_acquisition[wheel].status ==
                ROBOT_WHEEL_STARTUP_IDLE)
            {
                if (adapter->startup_baseline_pending[wheel] == 0U)
                    return 0U;

                /*
                 * Keep this atomic pre-output snapshot as the baseline, but
                 * do not start its timeout until SetWheel and sequencer
                 * confirmation both succeed below.
                 */
                startup_begin_pending = 1U;
                startup_baseline_pulse_count = snapshot->pulse_count[wheel];
            }
        }

        status = RobotL298nDrive_SetWheel(
            adapter->drive, hw_wheel, command);
        now_us = __HAL_TIM_GET_COUNTER(&htim2);

        if (status == ROBOT_L298N_DIRECTION_CHANGE_REQUIRED)
        {
            (void)memset(&adapter->stop_qualifier[wheel], 0,
                         sizeof(adapter->stop_qualifier[wheel]));
            (void)RobotWheelOutputSequencer_ConfirmCoast(
                sequence, now_us);
            (void)RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
                adapter, wheel, 0, now_us);
            return 1U;
        }

        if ((status != ROBOT_L298N_OK) ||
            (RobotWheelOutputSequencer_ConfirmApplied(
                 sequence, direction) == 0U))
            return 0U;

        now_us = __HAL_TIM_GET_COUNTER(&htim2);
        if (startup_begin_pending != 0U)
        {
            if (RobotWheelStartupAcquisition_Begin(
                    &adapter->startup_acquisition[wheel],
                    &adapter->config.startup[wheel],
                    startup_baseline_pulse_count, now_us) == 0U)
                return 0U;

            adapter->startup_baseline_pending[wheel] = 0U;
        }

        (void)memset(&adapter->stop_qualifier[wheel], 0,
                     sizeof(adapter->stop_qualifier[wheel]));
        if ((adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP) &&
            (command != 0) &&
            (adapter->startup_output_logged[wheel] == 0U))
        {
            if (adapter->diagnostic_observer != NULL)
                adapter->diagnostic_observer(
                    adapter->diagnostic_observer_context, now_us, 0x0018U,
                    0U, 0xFFFFFFFFUL, (int32_t)wheel, command,
                    (uint32_t)status,
                    (uint32_t)adapter->startup_acquisition[wheel].status);
            adapter->startup_output_logged[wheel] = 1U;
        }
        return 1U;
    }
}

uint8_t RobotStm32VacuumPlatformAdapter_Service(
    RobotStm32VacuumPlatformAdapter *adapter)
{
    RobotWheelEncoderSnapshot snapshot;
    uint32_t now_us;
    uint32_t elapsed_us = 0U;
    uint8_t active_mask = 0U;
    uint8_t wheel;
    uint8_t handoff_cycle = 0U;
    uint8_t all_active_feedback_valid = 1U;
    uint8_t all_active_ready = 0U;

    if ((adapter == NULL) || (adapter->initialized == 0U) ||
        (adapter->encoder == NULL) || (adapter->drive_attached == 0U) ||
        (adapter->drive_started == 0U) || (adapter->drive == NULL) ||
        (adapter->control.target_valid == 0U) ||
        (adapter->output_fault != 0U) ||
        (adapter->traction_fault_latched != 0U))
        return 0U;

    if (read_feedback_snapshot(adapter, &snapshot) == 0U)
    {
        latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_FEEDBACK_SNAPSHOT_FAILED,
                             ROBOT_STM32_TRACTION_FAULT_WHEEL_GLOBAL);
        return 0U;
    }

    now_us = snapshot.snapshot_timestamp_us;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        int32_t target =
            adapter->control.target_wheel_speed_mm_s[wheel];
        int32_t previous = adapter->managed_target_mm_s[wheel];

        if (target != 0)
            active_mask |= (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
                ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
                ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;

        if (target == 0)
        {
            adapter->wheel_mode[wheel] = WHEEL_CONTROL_INACTIVE;
            clear_wheel_startup(adapter, (RobotWheelEncoderId)wheel);
            RobotDifferentialDrive_ResetWheel(&adapter->pi_state[wheel]);
        }
        else if ((previous == 0) || (sign_i32(previous) != sign_i32(target)))
        {
            /* A commanded start/reversal gets a fresh direction epoch. */
            adapter->wheel_mode[wheel] = WHEEL_CONTROL_STARTUP;
            clear_wheel_startup(adapter, (RobotWheelEncoderId)wheel);
            RobotDifferentialDrive_ResetWheel(&adapter->pi_state[wheel]);
        }

        adapter->managed_target_mm_s[wheel] = target;
    }

    adapter->active_mask = active_mask;
    adapter->feedback.active_mask = active_mask;

    if (active_mask == 0U)
    {
        adapter->handoff_complete = 0U;
        adapter->service_clock_valid = 0U;
        adapter->pi_clock_valid = 0U;
    }
    else
    {
        if (adapter->service_clock_valid != 0U)
        {
            elapsed_us = now_us - adapter->last_service_timestamp_us;
            if ((elapsed_us == 0U) ||
                (elapsed_us > adapter->config.differential_drive.max_update_interval_us))
            {
                latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_SERVICE_CLOCK_INVALID,
                                     ROBOT_STM32_TRACTION_FAULT_WHEEL_GLOBAL);
                return 0U;
            }
        }
        adapter->last_service_timestamp_us = now_us;
        adapter->service_clock_valid = 1U;
    }

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
            ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
            ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
        uint8_t valid =
            (adapter->feedback.wheel[wheel].status ==
             ROBOT_WHEEL_SPEED_VALID) ? 1U : 0U;

        if ((active_mask & bit) == 0U)
            continue;

        if (valid == 0U)
        {
            all_active_feedback_valid = 0U;
            if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_CLOSED_LOOP)
            {
                /* Feedback loss after handoff is never an open-loop retry. */
                latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_ACTIVE_FEEDBACK_LOST,
                                         wheel);
                return 0U;
            }
            if ((adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP) &&
                (adapter->startup_acquisition[wheel].status ==
                 ROBOT_WHEEL_STARTUP_READY))
            {
                /* READY must remain valid while a peer is still acquiring. */
                latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_READY_FEEDBACK_LOST,
                                         wheel);
                return 0U;
            }
        }

        if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP)
        {
            RobotWheelStartupAcquisitionStatus startup_status =
                adapter->startup_acquisition[wheel].status;

            if ((startup_status == ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE) ||
                (startup_status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD))
            {
                RobotWheelStartupAcquisitionResult result =
                    RobotWheelStartupAcquisition_Update(
                        &adapter->startup_acquisition[wheel],
                        &adapter->config.startup[wheel],
                        snapshot.pulse_count[wheel],
                        snapshot.last_edge_timestamp_us[wheel],
                        valid,
                        now_us);
                if ((result == ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT) ||
                    (result == ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT))
                {
                    latch_traction_fault(adapter,
                        (result == ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT) ?
                            ROBOT_STM32_TRACTION_FAULT_FIRST_EDGE_TIMEOUT :
                            ROBOT_STM32_TRACTION_FAULT_PERIOD_TIMEOUT,
                        wheel);
                    return 0U;
                }
                if (result == ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT)
                {
                    latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_STARTUP_RESULT_INVALID,
                                         wheel);
                    return 0U;
                }
            }
        }
    }

    adapter->feedback.control_valid =
        ((active_mask != 0U) && (all_active_feedback_valid != 0U)) ?
        1U : 0U;

    all_active_ready = (active_mask != 0U) ?
        all_active_wheels_ready(adapter, active_mask) : 0U;

    if ((active_mask != 0U) && (all_active_ready != 0U))
    {
        uint8_t any_startup = 0U;
        for (wheel = 0U; wheel < 2U; ++wheel)
        {
            if (((active_mask & (1U << wheel)) != 0U) &&
                (adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP))
                any_startup = 1U;
        }

        if ((adapter->handoff_complete == 0U) || (any_startup != 0U))
        {
            if (perform_shared_handoff(adapter, active_mask) == 0U)
            {
                latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_SHARED_HANDOFF_FAILED,
                                     ROBOT_STM32_TRACTION_FAULT_WHEEL_GLOBAL);
                return 0U;
            }
            handoff_cycle = 1U;
        }
    }

    adapter->control.control_valid =
        (active_mask != 0U) ? 1U : 0U;
    adapter->control.active_mask = active_mask;

    /*
     * If a newly active/reversing wheel is still acquiring feedback, already
     * closed-loop peers hold their last applied duty. No wheel integrates PI
     * until the whole current active set is qualified and shared handoff has
     * completed.
     */
    if ((active_mask != 0U) &&
        (all_active_ready != 0U) &&
        (adapter->handoff_complete != 0U) &&
        (handoff_cycle == 0U))
    {
        if (adapter->pi_clock_valid == 0U)
        {
            adapter->last_pi_update_us = now_us;
            adapter->pi_clock_valid = 1U;
        }
        else
        {
            uint32_t pi_elapsed_us = now_us - adapter->last_pi_update_us;
            if ((pi_elapsed_us == 0U) ||
                (pi_elapsed_us > adapter->config.differential_drive.max_update_interval_us))
            {
                latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_PI_INTERVAL_INVALID,
                                     ROBOT_STM32_TRACTION_FAULT_WHEEL_GLOBAL);
                return 0U;
            }

            for (wheel = 0U; wheel < 2U; ++wheel)
            {
                if (adapter->wheel_mode[wheel] != WHEEL_CONTROL_CLOSED_LOOP)
                    continue;

                if (RobotDifferentialDrive_UpdateWheelPI(
                        &adapter->config.differential_drive,
                        &adapter->pi_state[wheel],
                        adapter->control.target_wheel_speed_mm_s[wheel],
                        adapter->feedback.wheel[wheel].signed_speed_mm_s,
                        pi_elapsed_us,
                        &adapter->control.wheel_duty_permille[wheel]) == 0U)
                {
                    latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_PI_UPDATE_FAILED,
                                         wheel);
                    return 0U;
                }
            }
            adapter->last_pi_update_us = now_us;
            adapter->control.updated_at_us = now_us;
        }
    }

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        int16_t requested_duty = 0;
        int32_t target = adapter->control.target_wheel_speed_mm_s[wheel];

        if (target != 0)
        {
            if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_STARTUP)
            {
                uint16_t startup_duty =
                    (adapter->startup_acquisition[wheel].status ==
                     ROBOT_WHEEL_STARTUP_IDLE) ?
                    adapter->config.startup[wheel].startup_duty_permille :
                    adapter->startup_acquisition[wheel].current_duty_permille;
                requested_duty = (target < 0) ?
                    -(int16_t)startup_duty : (int16_t)startup_duty;
            }
            else if (adapter->wheel_mode[wheel] == WHEEL_CONTROL_CLOSED_LOOP)
            {
                requested_duty = adapter->control.wheel_duty_permille[wheel];
            }
        }
        else
        {
            adapter->control.wheel_duty_permille[wheel] = 0;
        }

        if (apply_one_wheel(
                adapter, (RobotWheelEncoderId)wheel,
                &snapshot, requested_duty, now_us) == 0U)
        {
            adapter->output_fault = 1U;
            latch_traction_fault(adapter, ROBOT_STM32_TRACTION_FAULT_OUTPUT_APPLY_FAILED,
                                     wheel);
            return 0U;
        }
    }

    if (active_mask == 0U)
    {
        adapter->control.control_valid = 0U;
        adapter->control.wheel_duty_permille[0] = 0;
        adapter->control.wheel_duty_permille[1] = 0;
    }
    else
    {
        uint8_t all_closed_loop = 1U;
        for (wheel = 0U; wheel < 2U; ++wheel)
        {
            uint8_t bit = (wheel == ROBOT_WHEEL_ENCODER_LEFT) ?
                ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID :
                ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID;
            if (((active_mask & bit) != 0U) &&
                (adapter->wheel_mode[wheel] != WHEEL_CONTROL_CLOSED_LOOP))
                all_closed_loop = 0U;
        }
        adapter->control.control_valid = all_closed_loop;
    }

    adapter->feedback.active_mask = active_mask;
    adapter->feedback.control_valid =
        ((active_mask != 0U) && (all_active_feedback_valid != 0U)) ?
        1U : 0U;
    return 1U;
}
