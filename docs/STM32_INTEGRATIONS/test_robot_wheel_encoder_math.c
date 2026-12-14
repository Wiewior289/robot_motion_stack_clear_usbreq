#include "robot_wheel_encoder_math.h"

#include <assert.h>
#include <stdio.h>

static void test_distance_scale(void)
{
    uint64_t distance_um = 0U;
    assert(RobotWheelEncoderMath_CountsToDistanceUm(
        720U, 720U, 191640U, &distance_um) == 1U);
    assert(distance_um == 191640U);

    assert(RobotWheelEncoderMath_CountsToDistanceUm(
        751U, 720U, 191640U, &distance_um) == 1U);
    assert(distance_um >= 199900U && distance_um <= 200200U);
}

static void test_speed_conversion_and_direction_inference(void)
{
    int32_t speed = 0;
    assert(RobotWheelEncoderMath_ComputeSpeedMmS(
        10U, 200000U, 720U, 191640U, 1, &speed) == 1U);
    assert(speed == 13);

    assert(RobotWheelEncoderMath_ComputeSpeedMmS(
        10U, 200000U, 720U, 191640U, -1, &speed) == 1U);
    assert(speed == -13);

    assert(RobotWheelEncoderMath_ComputeSpeedMmS(
        0U, 200000U, 720U, 191640U, 1, &speed) == 1U);
    assert(speed == 0);
}

static void test_rejects_invalid_scaling(void)
{
    uint64_t distance = 0U;
    int32_t speed = 0;

    assert(RobotWheelEncoderMath_CountsToDistanceUm(
        100U, 0U, 191640U, &distance) == 0U);
    assert(RobotWheelEncoderMath_ComputeSpeedMmS(
        1U, 0U, 720U, 191640U, 1, &speed) == 0U);
    assert(RobotWheelEncoderMath_ComputeSpeedMmS(
        1U, 1000U, 720U, 191640U, 2, &speed) == 0U);
}

int main(void)
{
    test_distance_scale();
    test_speed_conversion_and_direction_inference();
    test_rejects_invalid_scaling();
    puts("ROBOT WHEEL ENCODER MATH tests: PASS");
    return 0;
}
