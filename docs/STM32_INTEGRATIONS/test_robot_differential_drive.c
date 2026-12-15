#include "robot_differential_drive.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static RobotDifferentialDriveConfig make_config(void)
{
    RobotDifferentialDriveConfig config;
    memset(&config, 0, sizeof(config));
    config.track_width_mm = 300U;
    config.max_wheel_speed_mm_s = 500;
    config.max_pwm_permille = 1000U;
    config.kp_q8 = 256U;
    config.ki_q8 = 0U;
    config.integral_limit_permille = 500;
    config.max_update_interval_us = 100000U;
    return config;
}

static void test_straight_and_in_place_kinematics(void)
{
    RobotDifferentialDriveConfig config = make_config();
    int32_t left = 0;
    int32_t right = 0;

    assert(RobotDifferentialDrive_ComputeWheelTargets(
        &config, 200, 0, &left, &right) == 1U);
    assert(left == 200 && right == 200);

    assert(RobotDifferentialDrive_ComputeWheelTargets(
        &config, 0, 1000, &left, &right) == 1U);
    assert(left == -150 && right == 150);

    assert(RobotDifferentialDrive_ComputeWheelTargets(
        &config, 200, 1000, &left, &right) == 1U);
    assert(left == 50 && right == 350);
}

static void test_curvature_preserving_saturation(void)
{
    RobotDifferentialDriveConfig config = make_config();
    int32_t left = 0;
    int32_t right = 0;

    assert(RobotDifferentialDrive_ComputeWheelTargets(
        &config, 1000, 0, &left, &right) == 1U);
    assert(left == 500 && right == 500);

    assert(RobotDifferentialDrive_ComputeWheelTargets(
        &config, 1000, 1000, &left, &right) == 1U);
    assert(left == 369 && right == 500);
}

static void test_feedforward_and_pi(void)
{
    RobotDifferentialDriveConfig config = make_config();
    RobotDifferentialDriveWheelState state = {0};
    int16_t duty = 0;

    /* FF=200 permille, P=100 permille. */
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 0, 10000U, &duty) == 1U);
    assert(duty == 300);

    config.ki_q8 = 256U;
    RobotDifferentialDrive_ResetWheel(&state);
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 0, 100000U, &duty) == 1U);
    assert(state.integral_permille == 10);
    assert(duty == 310);

    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 0, 0, 10000U, &duty) == 1U);
    assert(duty == 0);
    assert(state.integral_permille == 0);
}

static void test_signed_projection_and_no_pi_reversal(void)
{
    RobotDifferentialDriveConfig config = make_config();
    RobotDifferentialDriveWheelState state = {0};
    int16_t duty = 0;

    /* Physical motion opposite the target increases error; output stays +. */
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, -100, 10000U, &duty) == 1U);
    assert(duty == 400);

    RobotDifferentialDrive_ResetWheel(&state);
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, -100, 100, 10000U, &duty) == 1U);
    assert(duty == -400);

    /* Overspeed can reduce effort to the one-permille hold command, never reverse. */
    RobotDifferentialDrive_ResetWheel(&state);
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 300, 10000U, &duty) == 1U);
    assert(duty == 1);
}

static void test_bumpless_pi_tracking(void)
{
    RobotDifferentialDriveConfig config = make_config();
    RobotDifferentialDriveWheelState state = {0};
    int16_t duty = 0;

    assert(RobotDifferentialDrive_TrackWheelPI(
        &config, &state, 100, 0, 300) == 1U);
    assert(state.integral_permille == 0);
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 0, 10000U, &duty) == 1U);
    assert(duty == 300);

    assert(RobotDifferentialDrive_TrackWheelPI(
        &config, &state, 100, 0, -300) == 0U);
    assert(RobotDifferentialDrive_TrackWheelPI(
        &config, &state, 100, 0, 900) == 0U);
}

static void test_output_saturation_and_invalid_dt(void)
{
    RobotDifferentialDriveConfig config = make_config();
    RobotDifferentialDriveWheelState state = {0};
    int16_t duty = 0;

    config.kp_q8 = 4096U;
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 500, 0, 10000U, &duty) == 1U);
    assert(duty == 1000);

    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 0, 200000U, &duty) == 0U);
    assert(duty == 0);
}

static void test_lower_saturation_does_not_wind_down_integral(void)
{
    RobotDifferentialDriveConfig config = make_config();
    RobotDifferentialDriveWheelState state = {0};
    int16_t duty = 0;

    config.ki_q8 = 256U;
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 500, 100000U, &duty) == 1U);
    assert(duty == 1);
    assert(state.integral_permille == 0);
}

int main(void)
{
    test_straight_and_in_place_kinematics();
    test_curvature_preserving_saturation();
    test_feedforward_and_pi();
    test_signed_projection_and_no_pi_reversal();
    test_bumpless_pi_tracking();
    test_output_saturation_and_invalid_dt();
    test_lower_saturation_does_not_wind_down_integral();
    puts("ROBOT DIFFERENTIAL DRIVE tests: PASS");
    return 0;
}
