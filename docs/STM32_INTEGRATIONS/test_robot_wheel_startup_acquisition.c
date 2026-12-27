#include "robot_wheel_startup_acquisition.h"

#include <assert.h>
#include <stdio.h>

static RobotWheelStartupAcquisitionConfig cfg(void)
{
    RobotWheelStartupAcquisitionConfig config = {400U, 100000U, 80000U};
    return config;
}

static RobotWheelStartupAcquisitionResult update(
    RobotWheelStartupAcquisition *state,
    const RobotWheelStartupAcquisitionConfig *config,
    uint32_t pulse_count,
    uint32_t last_edge_timestamp_us,
    uint8_t feedback_valid,
    uint32_t now_us)
{
    return RobotWheelStartupAcquisition_Update(
        state, config, pulse_count, last_edge_timestamp_us,
        feedback_valid, now_us);
}

static void test_progression(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 10U, 1000U));
    assert(update(&state, &config, 10U, 0U, 0U, 2000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);

    assert(update(&state, &config, 11U, 3000U, 0U, 3000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(state.first_edge_at_us == 3000U);

    assert(update(&state, &config, 12U, 12000U, 0U, 12000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(state.current_duty_permille == 400U);

    assert(update(&state, &config, 12U, 12000U, 1U, 13000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_READY);
    assert(state.current_duty_permille == 400U);
}

static void test_first_edge_timeout(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 1000U));
    assert(update(&state, &config, 0U, 0U, 0U, 101001U) ==
           ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT);
    assert(state.status == ROBOT_WHEEL_STARTUP_FAULT);

    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 5U, 1000U));
    assert(update(&state, &config, 6U, 2000U, 0U, 2000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(update(&state, &config, 6U, 2000U, 0U, 82001U) ==
           ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT);
}

static void test_captured_edge_before_deadline_survives_late_service(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 1000U));

    /* First edge at +99.5 ms; the 1 kHz service sees it at +101 ms. */
    assert(update(&state, &config, 1U, 100500U, 0U, 102000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(state.first_edge_at_us == 100500U);
}

static void test_edge_after_deadline_is_rejected(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 1000U));
    assert(update(&state, &config, 1U, 101001U, 0U, 102000U) ==
           ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT);
    assert(state.status == ROBOT_WHEEL_STARTUP_FAULT);
}

static void test_edge_between_baseline_and_output_start(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    /* Baseline predates output; this captured edge falls in the tiny gap. */
    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 20U, 5000U));
    assert(update(&state, &config, 21U, 4998U, 0U, 5001U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(state.first_edge_at_us == 5000U);
}

static void test_period_timeout_and_wrap(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    assert(RobotWheelStartupAcquisition_Begin(
        &state, &config, UINT32_MAX, UINT32_MAX - 100U));
    assert(update(&state, &config, 0U, UINT32_MAX - 50U, 0U,
                  UINT32_MAX - 50U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);

    assert(update(&state, &config, 1U, 25U, 1U, 25U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_READY);
    RobotWheelStartupAcquisition_Cancel(&state);
    assert(state.status == ROBOT_WHEEL_STARTUP_IDLE);
}

static void test_invalid(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = cfg();

    config.startup_duty_permille = 1001U;
    assert(!RobotWheelStartupAcquisition_ValidateConfig(&config));
    config = cfg();
    config.first_edge_timeout_us = 0U;
    assert(!RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 0U));
}

static void test_breakaway_ramp_profile_and_absolute_timeout(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = {500U, 100000U, 50000U};
    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 1000U));
    assert(state.current_duty_permille == 500U);
    assert(update(&state, &config, 0U, 0U, 0U, 30999U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 500U);
    assert(update(&state, &config, 0U, 0U, 0U, 31000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 575U);
    assert(update(&state, &config, 0U, 0U, 0U, 60999U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 575U);
    assert(update(&state, &config, 0U, 0U, 0U, 61000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 650U);
    assert(update(&state, &config, 0U, 0U, 0U, 91000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 725U);
    assert(update(&state, &config, 0U, 0U, 0U, 101001U) == ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT);
    assert(state.current_duty_permille == 725U);
}

static void test_first_edge_stops_ramp_and_holds_duty_until_period_is_valid(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = {500U, 100000U, 50000U};
    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 1000U));
    assert(update(&state, &config, 0U, 0U, 0U, 31000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 575U);
    assert(update(&state, &config, 1U, 32000U, 0U, 32000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(state.first_edge_at_us == 32000U);
    assert(state.current_duty_permille == 575U);
    assert(update(&state, &config, 1U, 32000U, 0U, 61000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(update(&state, &config, 1U, 32000U, 0U, 81000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.current_duty_permille == 575U);
    assert(update(&state, &config, 2U, 82000U, 1U, 82000U) == ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_READY);
    assert(state.current_duty_permille == 575U);
}

static void test_period_timeout_is_absolute_and_precedes_ramp_step(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = {100U, 100000U, 20000U};

    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 1000U));
    assert(update(&state, &config, 1U, 2000U, 0U, 2000U) ==
           ROBOT_WHEEL_STARTUP_OK);
    assert(state.status == ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
    assert(state.current_duty_permille == 100U);

    /* Even though a ramp step is due, period timeout wins and duty is unchanged. */
    assert(update(&state, &config, 1U, 2000U, 0U, 22001U) ==
           ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT);
    assert(state.current_duty_permille == 100U);
}

static void test_zero_duty_does_not_bypass_startup_timeout(void)
{
    RobotWheelStartupAcquisition state = {0};
    RobotWheelStartupAcquisitionConfig config = {0U, 100U, 100U};

    assert(RobotWheelStartupAcquisition_ValidateConfig(&config));
    assert(RobotWheelStartupAcquisition_Begin(&state, &config, 0U, 100U));
    assert(update(&state, &config, 0U, 0U, 0U, 201U) ==
           ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT);
    assert(state.status == ROBOT_WHEEL_STARTUP_FAULT);
}

int main(void)
{
    test_progression();
    test_first_edge_timeout();
    test_captured_edge_before_deadline_survives_late_service();
    test_edge_after_deadline_is_rejected();
    test_edge_between_baseline_and_output_start();
    test_period_timeout_and_wrap();
    test_invalid();
    test_zero_duty_does_not_bypass_startup_timeout();
    test_breakaway_ramp_profile_and_absolute_timeout();
    test_first_edge_stops_ramp_and_holds_duty_until_period_is_valid();
    test_period_timeout_is_absolute_and_precedes_ramp_step();
    puts("ROBOT WHEEL STARTUP ACQUISITION tests: PASS");
    return 0;
}
