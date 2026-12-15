#include "robot_wheel_output_sequencer.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>

static void test_first_start_does_not_wait_for_reversal_deadtime(void)
{
    RobotWheelOutputSequencer sequencer;
    int16_t command = 0;
    RobotWheelOutputSequencer_Init(&sequencer);

    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 250, 1000U, 50000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_APPLY);
    assert(command == 250);
    assert(RobotWheelOutputSequencer_ConfirmApplied(&sequencer, 1) == 1U);
}

static void test_reversal_requires_coast_confirmation_and_deadtime(void)
{
    RobotWheelOutputSequencer sequencer;
    int16_t command = 0;
    RobotWheelOutputSequencer_Init(&sequencer);

    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 400, 1000U, 50000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_APPLY);
    assert(RobotWheelOutputSequencer_ConfirmApplied(&sequencer, 1) == 1U);

    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -300, 2000U, 50000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_COAST);
    assert(command == 0);
    assert(RobotWheelOutputSequencer_ConfirmCoast(
        &sequencer, 2000U) == 1U);

    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -300, 51999U, 50000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_WAIT);
    assert(command == 0);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -300, 52000U, 50000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_WAIT);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -300, 52000U, 50000U, 1U, &command) ==
        ROBOT_WHEEL_OUTPUT_APPLY);
    assert(command == -300);
    assert(RobotWheelOutputSequencer_ConfirmApplied(&sequencer, -1) == 1U);
}

static void test_latest_requested_sign_wins_during_wait(void)
{
    RobotWheelOutputSequencer sequencer;
    int16_t command = 0;
    RobotWheelOutputSequencer_Init(&sequencer);

    assert(RobotWheelOutputSequencer_ConfirmApplied(&sequencer, 1) == 1U);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -200, 1000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_COAST);
    assert(RobotWheelOutputSequencer_ConfirmCoast(&sequencer, 1000U) == 1U);

    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 0, 5000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_HOLD);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 150, 5000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_WAIT);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 150, 11000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_WAIT);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 150, 11000U, 10000U, 1U, &command) ==
        ROBOT_WHEEL_OUTPUT_APPLY);
    assert(command == 150);
}

static void test_coast_and_same_direction_updates(void)
{
    RobotWheelOutputSequencer sequencer;
    int16_t command = 0;
    RobotWheelOutputSequencer_Init(&sequencer);

    assert(RobotWheelOutputSequencer_ConfirmApplied(&sequencer, -1) == 1U);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -120, 1000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_APPLY);
    assert(command == -120);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 0, 2000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_COAST);
    assert(RobotWheelOutputSequencer_ConfirmCoast(&sequencer, 2000U) == 1U);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 0, 3000U, 10000U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_HOLD);
}

static void test_uint32_wrap_and_invalid_inputs(void)
{
    RobotWheelOutputSequencer sequencer;
    int16_t command = 0;
    RobotWheelOutputSequencer_Init(&sequencer);
    assert(RobotWheelOutputSequencer_ConfirmApplied(&sequencer, 1) == 1U);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -100, 10U, 100U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_COAST);
    assert(RobotWheelOutputSequencer_ConfirmCoast(
        &sequencer, UINT32_MAX - 50U) == 1U);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -100, 48U, 100U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_WAIT);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -100, 49U, 100U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_WAIT);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, -100, 49U, 100U, 1U, &command) ==
        ROBOT_WHEEL_OUTPUT_APPLY);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 1001, 100U, 100U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_INVALID);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 100, 100U, 0U, 0U, &command) ==
        ROBOT_WHEEL_OUTPUT_INVALID);
    assert(RobotWheelOutputSequencer_Step(
        &sequencer, 100, 100U, 100U, 2U, &command) ==
        ROBOT_WHEEL_OUTPUT_INVALID);
}

int main(void)
{
    test_first_start_does_not_wait_for_reversal_deadtime();
    test_reversal_requires_coast_confirmation_and_deadtime();
    test_latest_requested_sign_wins_during_wait();
    test_coast_and_same_direction_updates();
    test_uint32_wrap_and_invalid_inputs();
    puts("ROBOT WHEEL OUTPUT SEQUENCER tests: PASS");
    return 0;
}
