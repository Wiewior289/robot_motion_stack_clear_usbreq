#include "robot_wheel_stop_qualifier.h"

#include <limits.h>
#include <stddef.h>

static uint8_t valid_wheel(RobotWheelEncoderId wheel)
{
    return ((wheel == ROBOT_WHEEL_ENCODER_LEFT) ||
            (wheel == ROBOT_WHEEL_ENCODER_RIGHT)) ? 1U : 0U;
}

static uint8_t compute_required_interval(
    const RobotWheelStopQualifierConfig *config,
    uint32_t *out_interval_us)
{
    uint64_t numerator;
    uint64_t denominator;
    uint64_t interval;

    if ((config == NULL) || (out_interval_us == NULL) ||
        (config->counts_per_revolution == 0U) ||
        (config->wheel_circumference_um == 0U) ||
        (config->max_qualified_speed_mm_s == 0U) ||
        (config->min_coast_quiet_us == 0U) ||
        (config->min_coast_quiet_us > (uint32_t)INT32_MAX))
        return 0U;

    numerator = (uint64_t)config->wheel_circumference_um * 1000ULL;
    denominator = (uint64_t)config->counts_per_revolution *
                  (uint64_t)config->max_qualified_speed_mm_s;
    interval = (numerator + denominator - 1ULL) / denominator;

    /* The configured physical quiet floor is independent of pulse geometry. */
    if (interval < (uint64_t)config->min_coast_quiet_us)
        interval = config->min_coast_quiet_us;

    if ((interval == 0ULL) || (interval > (uint64_t)INT32_MAX))
        return 0U;

    *out_interval_us = (uint32_t)interval;
    return 1U;
}

uint8_t RobotWheelStopQualifier_ValidateConfig(
    const RobotWheelStopQualifierConfig *config)
{
    uint32_t required_interval_us;
    return compute_required_interval(config, &required_interval_us);
}

uint8_t RobotWheelStopQualifier_BeginCoast(
    RobotWheelStopQualifier *qualifier,
    const RobotWheelStopQualifierConfig *config,
    const RobotWheelEncoderSnapshot *snapshot,
    RobotWheelEncoderId wheel)
{
    uint32_t required_interval_us;

    if ((qualifier == NULL) || (snapshot == NULL) ||
        (valid_wheel(wheel) == 0U) ||
        (snapshot->capture_active == 0U) ||
        (snapshot->edge_seen[wheel] == 0U) ||
        (compute_required_interval(config, &required_interval_us) == 0U))
    {
        if (qualifier != NULL)
        {
            qualifier->armed = 0U;
            qualifier->status = ROBOT_WHEEL_STOP_UNKNOWN;
        }
        return 0U;
    }

    qualifier->coast_started_us = snapshot->snapshot_timestamp_us;
    qualifier->last_pulse_timestamp_us =
        snapshot->last_edge_timestamp_us[wheel];
    qualifier->last_pulse_count = snapshot->pulse_count[wheel];
    qualifier->required_no_pulse_us = required_interval_us;
    qualifier->status = ROBOT_WHEEL_STOP_NOT_QUIET;
    qualifier->armed = 1U;
    return 1U;
}

RobotWheelStopQualifierStatus RobotWheelStopQualifier_Update(
    RobotWheelStopQualifier *qualifier,
    const RobotWheelEncoderSnapshot *snapshot,
    RobotWheelEncoderId wheel)
{
    uint32_t coast_age_us;
    uint32_t pulse_age_us;

    if (qualifier == NULL)
        return ROBOT_WHEEL_STOP_UNKNOWN;

    if ((snapshot == NULL) || (valid_wheel(wheel) == 0U) ||
        (qualifier->armed == 0U) ||
        (snapshot->capture_active == 0U) ||
        (snapshot->edge_seen[wheel] == 0U))
    {
        qualifier->armed = 0U;
        qualifier->status = ROBOT_WHEEL_STOP_UNKNOWN;
        return qualifier->status;
    }

    if (snapshot->pulse_count[wheel] != qualifier->last_pulse_count)
    {
        qualifier->last_pulse_count = snapshot->pulse_count[wheel];
        qualifier->last_pulse_timestamp_us =
            snapshot->last_edge_timestamp_us[wheel];
        qualifier->status = ROBOT_WHEEL_STOP_NOT_QUIET;
    }

    coast_age_us =
        snapshot->snapshot_timestamp_us - qualifier->coast_started_us;
    pulse_age_us =
        snapshot->snapshot_timestamp_us - qualifier->last_pulse_timestamp_us;

    if ((coast_age_us > (uint32_t)INT32_MAX) ||
        (pulse_age_us > (uint32_t)INT32_MAX))
    {
        qualifier->status = ROBOT_WHEEL_STOP_UNKNOWN;
        qualifier->armed = 0U;
        return qualifier->status;
    }

    if ((coast_age_us >= qualifier->required_no_pulse_us) &&
        (pulse_age_us >= qualifier->required_no_pulse_us))
        qualifier->status = ROBOT_WHEEL_STOP_QUIET;
    else
        qualifier->status = ROBOT_WHEEL_STOP_NOT_QUIET;

    return qualifier->status;
}
