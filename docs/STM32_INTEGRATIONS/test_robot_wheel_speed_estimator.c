#include "robot_wheel_speed_estimator.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static const RobotWheelSpeedEstimatorConfig k_config = {
    720U,
    191640U,
    100000U
};

static RobotWheelSpeedInput make_input(void)
{
    RobotWheelSpeedInput input;
    (void)memset(&input, 0, sizeof(input));
    input.capture_active = 1U;
    return input;
}

static void test_no_edge_is_not_zero_speed(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 5000U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_NO_EDGE);
    assert(estimate.edge_age_us == UINT32_MAX);
    assert(estimate.signed_speed_mm_s == 0);
}

static void test_first_edge_has_no_period_yet(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;

    input.edge_seen = 1U;
    input.last_edge_timestamp_us = 1000U;
    input.pulse_count = 1U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 1100U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_NO_PERIOD);
    assert(estimate.edge_age_us == 100U);
}

static void test_valid_speed_and_inferred_sign(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;

    input.edge_seen = 1U;
    input.pulse_period_us = 20000U;
    input.last_edge_timestamp_us = 1000000U;
    input.pulse_count = 11U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 1050000U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_VALID);
    assert(estimate.speed_magnitude_mm_s == 13U);
    assert(estimate.signed_speed_mm_s == 13);

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 1050000U, -1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_VALID);
    assert(estimate.speed_magnitude_mm_s == 13U);
    assert(estimate.signed_speed_mm_s == -13);
}

static void test_direction_unknown_is_not_signed_zero_velocity(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;

    input.edge_seen = 1U;
    input.pulse_period_us = 10000U;
    input.last_edge_timestamp_us = 1000U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 2000U, 0, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_DIRECTION_UNKNOWN);
    assert(estimate.speed_magnitude_mm_s == 26U);
    assert(estimate.signed_speed_mm_s == 0);
}

static void test_stale_edge_is_rejected(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;

    input.edge_seen = 1U;
    input.pulse_period_us = 100000U;
    input.last_edge_timestamp_us = 1000U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 101001U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_STALE);
    assert(estimate.speed_magnitude_mm_s == 0U);
    assert(estimate.signed_speed_mm_s == 0);
}

static void test_age_boundary_and_uint32_wrap(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;

    input.edge_seen = 1U;
    input.pulse_period_us = 200000U;
    input.last_edge_timestamp_us = UINT32_MAX - 49U;

    /* now=99950 gives unsigned age 100000 us across TIM2 wrap. */
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 99950U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_VALID);
    assert(estimate.edge_age_us == 100000U);

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 99951U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_STALE);
    assert(estimate.edge_age_us == 100001U);
}

static void test_invalid_inputs_and_capture_state(void)
{
    RobotWheelSpeedInput input = make_input();
    RobotWheelSpeedEstimate estimate;
    RobotWheelSpeedEstimatorConfig invalid = k_config;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, NULL, 0U, 1, &estimate) == 0U);
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 0U, 2, &estimate) == 0U);

    invalid.max_edge_age_us = 0U;
    assert(RobotWheelSpeedEstimator_Estimate(
        &invalid, &input, 0U, 1, &estimate) == 0U);
    invalid = k_config;
    invalid.max_edge_age_us = UINT32_MAX;
    assert(RobotWheelSpeedEstimator_Estimate(
        &invalid, &input, 0U, 1, &estimate) == 0U);

    input.capture_active = 0U;
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &input, 0U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_INVALID);
}

int main(void)
{
    test_no_edge_is_not_zero_speed();
    test_first_edge_has_no_period_yet();
    test_valid_speed_and_inferred_sign();
    test_direction_unknown_is_not_signed_zero_velocity();
    test_stale_edge_is_rejected();
    test_age_boundary_and_uint32_wrap();
    test_invalid_inputs_and_capture_state();
    puts("ROBOT WHEEL SPEED ESTIMATOR tests: PASS");
    return 0;
}
