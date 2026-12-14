#include "robot_motion_signal_preprocessor.h"

#define GRAVITY_MAX_AGE_NS 50000000ULL

uint8_t RobotMotionSignal_PrepareRawAcceleration(
    const RobotMotionImuRecord *r,
    const float gravity[3],
    uint64_t gravity_timestamp_ns,
    uint8_t gravity_valid,
    uint64_t now_timestamp_ns,
    float out[3],
    uint8_t *out_gravity_compensated)
{
    uint8_t i;
    uint8_t fresh = 0U;
    if ((r == 0) || (out == 0) || (r->value_count < 3U) ||
        (r->has_nonfinite_value != 0U))
        return 0U;

    if ((gravity_valid != 0U) && (gravity != 0) &&
        (now_timestamp_ns >= gravity_timestamp_ns) &&
        ((now_timestamp_ns - gravity_timestamp_ns) <= GRAVITY_MAX_AGE_NS))
        fresh = 1U;

    for (i = 0U; i < 3U; i++)
    {
        out[i] = r->values[i];
        if ((r->sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED) &&
            ((r->sample_flags & ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT) != 0U) &&
            (r->value_count >= 6U))
            out[i] -= r->values[i + 3U];
        if (fresh != 0U)
            out[i] -= gravity[i];
    }
    if (out_gravity_compensated != 0)
        *out_gravity_compensated = fresh;
    return 1U;
}
