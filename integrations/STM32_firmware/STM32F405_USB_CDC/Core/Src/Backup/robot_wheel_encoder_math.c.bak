#include "robot_wheel_encoder_math.h"

#include <limits.h>

uint8_t RobotWheelEncoderMath_CountsToDistanceUm(
    uint32_t pulse_count,
    uint32_t counts_per_revolution,
    uint32_t wheel_circumference_um,
    uint64_t *out_distance_um)
{
    if ((out_distance_um == 0) || (counts_per_revolution == 0U) ||
        (wheel_circumference_um == 0U))
        return 0U;

    *out_distance_um =
        ((uint64_t)pulse_count * (uint64_t)wheel_circumference_um) /
        (uint64_t)counts_per_revolution;
    return 1U;
}

uint8_t RobotWheelEncoderMath_ComputeSpeedMmS(
    uint32_t pulse_delta,
    uint32_t elapsed_us,
    uint32_t counts_per_revolution,
    uint32_t wheel_circumference_um,
    int8_t inferred_direction,
    int32_t *out_speed_mm_s)
{
    uint64_t multiplier;
    uint64_t numerator;
    uint64_t denominator;
    uint64_t speed;

    if ((out_speed_mm_s == 0) || (elapsed_us == 0U) ||
        (counts_per_revolution == 0U) || (wheel_circumference_um == 0U) ||
        ((inferred_direction != -1) && (inferred_direction != 0) &&
         (inferred_direction != 1)))
        return 0U;

    if ((pulse_delta == 0U) || (inferred_direction == 0))
    {
        *out_speed_mm_s = 0;
        return 1U;
    }

    multiplier = (uint64_t)pulse_delta * 1000ULL;
    if ((uint64_t)wheel_circumference_um > (UINT64_MAX / multiplier))
        return 0U;

    numerator = multiplier * (uint64_t)wheel_circumference_um;
    denominator = (uint64_t)counts_per_revolution *
                  (uint64_t)elapsed_us;
    if (denominator == 0U)
        return 0U;

    speed = numerator / denominator;
    if (speed > (uint64_t)INT32_MAX)
        speed = (uint64_t)INT32_MAX;

    *out_speed_mm_s = (inferred_direction < 0) ?
                      -(int32_t)speed : (int32_t)speed;
    return 1U;
}
