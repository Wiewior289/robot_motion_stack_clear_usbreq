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

static RobotWheelEncoderSnapshot make_snapshot(void)
{
    RobotWheelEncoderSnapshot snapshot;
    (void)memset(&snapshot, 0, sizeof(snapshot));
    snapshot.capture_active = 1U;
    return snapshot;
}

static void test_no_edge_is_not_zero_speed(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        5000U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_NO_EDGE);
    assert(estimate.edge_age_us == UINT32_MAX);
    assert(estimate.signed_speed_mm_s == 0);
}

static void test_first_edge_has_no_period_yet(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;

    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000U;
    snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 1U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        1100U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_NO_PERIOD);
    assert(estimate.edge_age_us == 100U);
}

static void test_valid_speed_and_inferred_sign(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;

    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 200000U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000000U;
    snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 11U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        1050000U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_VALID);
    assert(estimate.speed_magnitude_mm_s == 1U);
    assert(estimate.signed_speed_mm_s == 1);

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        1050000U, -1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_VALID);
    assert(estimate.speed_magnitude_mm_s == 1U);
    assert(estimate.signed_speed_mm_s == -1);
}

static void test_direction_unknown_is_not_signed_zero_velocity(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;

    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] = 100000U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 1000U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_RIGHT,
        2000U, 0, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_DIRECTION_UNKNOWN);
    assert(estimate.speed_magnitude_mm_s == 2U);
    assert(estimate.signed_speed_mm_s == 0);
}

static void test_stale_edge_is_rejected(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;

    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 100000U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 1000U;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        101001U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_STALE);
    assert(estimate.speed_magnitude_mm_s == 0U);
    assert(estimate.signed_speed_mm_s == 0);
}

static void test_age_boundary_and_uint32_wrap(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;

    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] = 200000U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = UINT32_MAX - 49U;

    /* now=50 gives unsigned age 100 us across TIM2 wrap. */
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        50U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_VALID);
    assert(estimate.edge_age_us == 100U);

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT,
        51U, 1, &estimate) == 1U);
    assert(estimate.status == ROBOT_WHEEL_SPEED_STALE);
    assert(estimate.edge_age_us == 101U);
}

static void test_invalid_inputs_and_capture_state(void)
{
    RobotWheelEncoderSnapshot snapshot = make_snapshot();
    RobotWheelSpeedEstimate estimate;
    RobotWheelSpeedEstimatorConfig invalid = k_config;

    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, NULL, 0U, 0U, 1, &estimate) == 0U);
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, 2U, 0U, 1, &estimate) == 0U);
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, 0U, 0U, 2, &estimate) == 0U);

    invalid.max_edge_age_us = 0U;
    assert(RobotWheelSpeedEstimator_Estimate(
        &invalid, &snapshot, 0U, 0U, 1, &estimate) == 0U);

    snapshot.capture_active = 0U;
    assert(RobotWheelSpeedEstimator_Estimate(
        &k_config, &snapshot, 0U, 0U, 1, &estimate) == 1U);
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
