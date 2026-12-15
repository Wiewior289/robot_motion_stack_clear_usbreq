#include "robot_wheel_stop_qualifier.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static RobotWheelStopQualifierConfig make_config(void)
{
    RobotWheelStopQualifierConfig config;
    config.counts_per_revolution = 720U;
    config.wheel_circumference_um = 191640U;
    config.max_qualified_speed_mm_s = 10U;
    config.min_coast_quiet_us = 50000U;
    return config;
}

static void test_requires_coast_and_no_pulse_window(void)
{
    RobotWheelStopQualifier qualifier = {0};
    RobotWheelStopQualifierConfig config = make_config();
    RobotWheelEncoderSnapshot snapshot = {0};

    snapshot.capture_active = 1U;
    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 100U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 100000U;
    snapshot.snapshot_timestamp_us = 100000U;

    assert(RobotWheelStopQualifier_BeginCoast(
        &qualifier, &config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) == 1U);
    assert(qualifier.required_no_pulse_us == 50000U);
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) ==
        ROBOT_WHEEL_STOP_NOT_QUIET);

    snapshot.snapshot_timestamp_us = 149999U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) ==
        ROBOT_WHEEL_STOP_NOT_QUIET);

    snapshot.snapshot_timestamp_us = 150000U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) ==
        ROBOT_WHEEL_STOP_QUIET);
}

static void test_any_new_pulse_restarts_quiet_window(void)
{
    RobotWheelStopQualifier qualifier = {0};
    RobotWheelStopQualifierConfig config = make_config();
    RobotWheelEncoderSnapshot snapshot = {0};

    snapshot.capture_active = 1U;
    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] = 1U;
    snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 10U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 100000U;
    snapshot.snapshot_timestamp_us = 100000U;

    assert(RobotWheelStopQualifier_BeginCoast(
        &qualifier, &config, &snapshot, ROBOT_WHEEL_ENCODER_RIGHT) == 1U);

    snapshot.snapshot_timestamp_us = 120000U;
    snapshot.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] = 11U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] = 120000U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_RIGHT) ==
        ROBOT_WHEEL_STOP_NOT_QUIET);

    snapshot.snapshot_timestamp_us = 146616U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_RIGHT) ==
        ROBOT_WHEEL_STOP_NOT_QUIET);

    /* The configured minimum quiet duration is a real lower bound. */
    snapshot.snapshot_timestamp_us = 169999U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_RIGHT) ==
        ROBOT_WHEEL_STOP_NOT_QUIET);

    snapshot.snapshot_timestamp_us = 170000U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_RIGHT) ==
        ROBOT_WHEEL_STOP_QUIET);
}

static void test_unknown_when_no_edge_or_capture_invalid(void)
{
    RobotWheelStopQualifier qualifier = {0};
    RobotWheelStopQualifierConfig config = make_config();
    RobotWheelEncoderSnapshot snapshot = {0};

    snapshot.capture_active = 1U;
    assert(RobotWheelStopQualifier_BeginCoast(
        &qualifier, &config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) == 0U);
    assert(qualifier.status == ROBOT_WHEEL_STOP_UNKNOWN);

    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] = 100U;
    snapshot.snapshot_timestamp_us = 100U;
    assert(RobotWheelStopQualifier_BeginCoast(
        &qualifier, &config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) == 1U);

    snapshot.capture_active = 0U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) ==
        ROBOT_WHEEL_STOP_UNKNOWN);
}

static void test_uint32_wrap_and_invalid_config(void)
{
    RobotWheelStopQualifier qualifier = {0};
    RobotWheelStopQualifierConfig config = make_config();
    RobotWheelEncoderSnapshot snapshot = {0};

    snapshot.capture_active = 1U;
    snapshot.edge_seen[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] = 1U;
    snapshot.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] =
        UINT32_MAX - 100U;
    snapshot.snapshot_timestamp_us = UINT32_MAX - 50U;

    assert(RobotWheelStopQualifier_BeginCoast(
        &qualifier, &config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) == 1U);
    snapshot.snapshot_timestamp_us = 50000U;
    assert(RobotWheelStopQualifier_Update(
        &qualifier, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) ==
        ROBOT_WHEEL_STOP_QUIET);

    config.max_qualified_speed_mm_s = 0U;
    assert(RobotWheelStopQualifier_BeginCoast(
        &qualifier, &config, &snapshot, ROBOT_WHEEL_ENCODER_LEFT) == 0U);
}

int main(void)
{
    test_requires_coast_and_no_pulse_window();
    test_any_new_pulse_restarts_quiet_window();
    test_unknown_when_no_edge_or_capture_invalid();
    test_uint32_wrap_and_invalid_config();
    puts("ROBOT WHEEL STOP QUALIFIER tests: PASS");
    return 0;
}
