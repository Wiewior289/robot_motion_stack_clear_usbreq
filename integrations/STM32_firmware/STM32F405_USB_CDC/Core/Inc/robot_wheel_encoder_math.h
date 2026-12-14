#ifndef ROBOT_WHEEL_ENCODER_MATH_H
#define ROBOT_WHEEL_ENCODER_MATH_H

#include <stdint.h>

uint8_t RobotWheelEncoderMath_CountsToDistanceUm(
    uint32_t pulse_count,
    uint32_t counts_per_revolution,
    uint32_t wheel_circumference_um,
    uint64_t *out_distance_um);

uint8_t RobotWheelEncoderMath_ComputeSpeedMmS(
    uint32_t pulse_delta,
    uint32_t elapsed_us,
    uint32_t counts_per_revolution,
    uint32_t wheel_circumference_um,
    int8_t inferred_direction,
    int32_t *out_speed_mm_s);

#endif
