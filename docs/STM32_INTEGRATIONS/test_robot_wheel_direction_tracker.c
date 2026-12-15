#include "robot_wheel_direction_tracker.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>

static void test_direction_requires_recorded_applied_state(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 100000U, 20000U) == 0);
    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 1, 10000U) == 1U);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 100000U, 20000U) == 1);
}

static void test_transition_inside_interval_invalidates_sign(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 1, 10000U) == 1U);
    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, -1, 95000U) == 1U);

    /* Interval is [80000, 100000]; reversal occurred inside it. */
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 100000U, 20000U) == 0);
}

static void test_transition_after_edge_invalidates_sign(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 1, 10000U) == 1U);
    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, -1, 100001U) == 1U);

    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 100000U, 20000U) == 0);
}

static void test_transition_before_interval_preserves_sign(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 1, 70000U) == 1U);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 100000U, 20000U) == 1);
}

static void test_coast_and_unknown_direction(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, -1, 10000U) == 1U);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 100000U, 20000U) == -1);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 0, 110000U) == 1U);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 120000U, 20000U) == 0);
}

static void test_uint32_timestamp_wrap(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 1, UINT32_MAX - 200U) == 1U);
    /* Change is 250 us before edge, outside a 100 us pulse interval. */
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 50U, 100U) == 1);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, -1, UINT32_MAX - 25U) == 1U);
    /* Change is 75 us before edge, inside the pulse interval. */
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 50U, 100U) == 0);
}

static void test_invalid_arguments_and_ambiguous_period(void)
{
    RobotWheelDirectionTracker tracker;
    RobotWheelDirectionTracker_Init(&tracker);

    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 2, 100U) == 0U);
    assert(RobotWheelDirectionTracker_SetAppliedDirection(
        &tracker, 1, 100U) == 1U);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 200U, 0U) == 0);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        &tracker, 200U, (uint32_t)INT32_MAX + 1U) == 0);
    assert(RobotWheelDirectionTracker_GetStableDirection(
        NULL, 200U, 100U) == 0);
}

int main(void)
{
    test_direction_requires_recorded_applied_state();
    test_transition_inside_interval_invalidates_sign();
    test_transition_after_edge_invalidates_sign();
    test_transition_before_interval_preserves_sign();
    test_coast_and_unknown_direction();
    test_uint32_timestamp_wrap();
    test_invalid_arguments_and_ambiguous_period();
    puts("ROBOT WHEEL DIRECTION TRACKER tests: PASS");
    return 0;
}
