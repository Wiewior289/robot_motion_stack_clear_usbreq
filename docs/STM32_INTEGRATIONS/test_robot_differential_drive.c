#include "robot_differential_drive.h"

#include <assert.h>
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
    assert(left == 350 && right == 500);
}

static void test_pi_proportional_integral_and_zero_target(void)
{
    RobotDifferentialDriveConfig config = make_config();
    RobotDifferentialDriveWheelState state = {0};
    int16_t duty = 0;

    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 0, 10000U, &duty) == 1U);
    assert(duty == 100);

    config.ki_q8 = 256U;
    RobotDifferentialDrive_ResetWheel(&state);
    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 100, 0, 100000U, &duty) == 1U);
    assert(state.integral_permille == 10);
    assert(duty == 110);

    assert(RobotDifferentialDrive_UpdateWheelPI(
        &config, &state, 0, 0, 10000U, &duty) == 1U);
    assert(duty == 0);
    assert(state.integral_permille == 0);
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

int main(void)
{
    test_straight_and_in_place_kinematics();
    test_curvature_preserving_saturation();
    test_pi_proportional_integral_and_zero_target();
    test_output_saturation_and_invalid_dt();
    puts("ROBOT DIFFERENTIAL DRIVE tests: PASS");
    return 0;
}
