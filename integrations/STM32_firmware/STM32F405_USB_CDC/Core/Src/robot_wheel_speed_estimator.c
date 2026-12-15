#include "robot_wheel_speed_estimator.h"

#include "robot_wheel_encoder_math.h"

#include <limits.h>
#include <string.h>

static uint8_t config_is_valid(const RobotWheelSpeedEstimatorConfig *config)
{
    return ((config != NULL) &&
            (config->counts_per_revolution != 0U) &&
            (config->wheel_circumference_um != 0U) &&
            (config->max_edge_age_us != 0U)) ? 1U : 0U;
}

uint8_t RobotWheelSpeedEstimator_Estimate(
    const RobotWheelSpeedEstimatorConfig *config,
    const RobotWheelEncoderSnapshot *snapshot,
    uint8_t wheel,
    uint32_t now_us,
    int8_t inferred_direction,
    RobotWheelSpeedEstimate *out_estimate)
{
    uint32_t age_us;
    int32_t magnitude_mm_s = 0;

    if ((config_is_valid(config) == 0U) ||
        (snapshot == NULL) ||
        (out_estimate == NULL) ||
        (wheel >= 2U) ||
        ((inferred_direction != -1) &&
         (inferred_direction != 0) &&
         (inferred_direction != 1)))
    {
        return 0U;
    }

    (void)memset(out_estimate, 0, sizeof(*out_estimate));
    out_estimate->status = ROBOT_WHEEL_SPEED_INVALID;
    out_estimate->pulse_count = snapshot->pulse_count[wheel];
    out_estimate->pulse_period_us = snapshot->pulse_period_us[wheel];
    out_estimate->edge_age_us = UINT32_MAX;

    if (snapshot->capture_active == 0U)
        return 1U;

    if (snapshot->edge_seen[wheel] == 0U)
    {
        out_estimate->status = ROBOT_WHEEL_SPEED_NO_EDGE;
        return 1U;
    }

    /* Unsigned subtraction is intentional: TIM2 is a free-running uint32 clock. */
    age_us = now_us - snapshot->last_edge_timestamp_us[wheel];
    out_estimate->edge_age_us = age_us;

    /*
     * Staleness takes precedence over period/direction. Never turn an old
     * pulse period into apparently current feedback.
     */
    if (age_us > config->max_edge_age_us)
    {
        out_estimate->status = ROBOT_WHEEL_SPEED_STALE;
        return 1U;
    }

    if (snapshot->pulse_period_us[wheel] == 0U)
    {
        out_estimate->status = ROBOT_WHEEL_SPEED_NO_PERIOD;
        return 1U;
    }

    if (RobotWheelEncoderMath_ComputeSpeedMmS(
            1U,
            snapshot->pulse_period_us[wheel],
            config->counts_per_revolution,
            config->wheel_circumference_um,
            1,
            &magnitude_mm_s) == 0U)
    {
        out_estimate->status = ROBOT_WHEEL_SPEED_INVALID;
        return 1U;
    }

    if (magnitude_mm_s < 0)
    {
        /* Defensive: the conversion was requested with positive direction. */
        out_estimate->status = ROBOT_WHEEL_SPEED_INVALID;
        return 1U;
    }

    out_estimate->speed_magnitude_mm_s = (uint32_t)magnitude_mm_s;

    if (inferred_direction == 0)
    {
        out_estimate->status = ROBOT_WHEEL_SPEED_DIRECTION_UNKNOWN;
        return 1U;
    }

    out_estimate->signed_speed_mm_s =
        (inferred_direction < 0) ? -magnitude_mm_s : magnitude_mm_s;
    out_estimate->status = ROBOT_WHEEL_SPEED_VALID;
    return 1U;
}
