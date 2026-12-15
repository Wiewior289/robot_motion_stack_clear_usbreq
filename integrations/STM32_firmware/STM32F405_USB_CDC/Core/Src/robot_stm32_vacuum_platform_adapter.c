#include "robot_stm32_vacuum_platform_adapter.h"

#include <stddef.h>
#include <string.h>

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
    uint8_t wheel;

    if (adapter == NULL)
        return 0U;

    /* Failed re-initialization must not leave a previously usable adapter. */
    (void)memset(adapter, 0, sizeof(*adapter));

    if ((encoder == NULL) || (config == NULL) ||
        (encoder->initialized == 0U) || (encoder->capture_active == 0U))
        return 0U;

    (void)memset(&validation_input, 0, sizeof(validation_input));
    validation_input.capture_active = 1U;

    for (wheel = 0U; wheel < 2U; ++wheel)
    {
        if (RobotWheelSpeedEstimator_Estimate(
                &config->wheel[wheel],
                &validation_input,
                0U,
                0,
                &validation_output) == 0U)
            return 0U;
    }

    (void)memset(adapter, 0, sizeof(*adapter));
    adapter->encoder = encoder;
    adapter->config = *config;
    RobotWheelDirectionTracker_Init(
        &adapter->direction[ROBOT_WHEEL_ENCODER_LEFT]);
    RobotWheelDirectionTracker_Init(
        &adapter->direction[ROBOT_WHEEL_ENCODER_RIGHT]);
    adapter->initialized = 1U;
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

    /* Publish both wheel estimates as one main-context feedback snapshot. */
    adapter->feedback = next_feedback;
    return 1U;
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
