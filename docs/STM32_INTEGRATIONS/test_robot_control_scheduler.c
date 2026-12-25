#include "robot_control_scheduler.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_configuration_is_explicit_and_bounded(void)
{
    RobotControlScheduler scheduler;
    memset(&scheduler, 0xA5, sizeof(scheduler));
    assert(RobotControlScheduler_Init(&scheduler, 100U, 0U, 0U) == 0U);
    assert(RobotControlScheduler_Init(&scheduler, 100U, 1000U, 1000U) == 0U);
    assert(RobotControlScheduler_Init(&scheduler, 100U, 0x80000000UL, 0U) == 0U);
    assert(RobotControlScheduler_Init(&scheduler, 100U, 1000U, 100U) == 1U);
    assert(scheduler.next_deadline_us == 1100U);
    assert(scheduler.fault_latched == 0U);
}

static void test_fixed_phase_and_no_catchup_burst(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0U, 1000U, 100U) == 1U);
    assert(RobotControlScheduler_Poll(&scheduler, 999U) ==
           ROBOT_CONTROL_SCHEDULER_NOT_DUE);
    assert(RobotControlScheduler_Poll(&scheduler, 1050U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(scheduler.next_deadline_us == 2000U);
    assert(RobotControlScheduler_Complete(&scheduler, 1100U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(RobotControlScheduler_Poll(&scheduler, 2050U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(scheduler.next_deadline_us == 3000U);
    assert(RobotControlScheduler_Complete(&scheduler, 2100U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
}

static void test_late_start_latches_without_replaying(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0U, 1000U, 100U) == 1U);
    assert(RobotControlScheduler_Poll(&scheduler, 1101U) ==
           ROBOT_CONTROL_SCHEDULER_OVERRUN);
    assert(scheduler.missed_deadline_count == 1U);
    assert(RobotControlScheduler_Poll(&scheduler, 2000U) ==
           ROBOT_CONTROL_SCHEDULER_OVERRUN);
    assert(scheduler.missed_deadline_count == 1U);
}

static void test_execution_overrun_latches(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0U, 1000U, 100U) == 1U);
    assert(RobotControlScheduler_Poll(&scheduler, 1000U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(RobotControlScheduler_Complete(&scheduler, 2001U) ==
           ROBOT_CONTROL_SCHEDULER_OVERRUN);
    assert(scheduler.execution_overrun_count == 1U);
    assert(scheduler.max_execution_us == 1001U);
    assert(RobotControlScheduler_Poll(&scheduler, 3000U) ==
           ROBOT_CONTROL_SCHEDULER_OVERRUN);
}

static void test_clock_wraparound(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0xFFFFFF00UL, 500U, 50U) == 1U);
    assert(RobotControlScheduler_Poll(&scheduler, 0x000000F4UL) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(RobotControlScheduler_Complete(&scheduler, 0x00000108UL) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
}

static void test_invalid_call_order(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0U, 1000U, 100U) == 1U);
    assert(RobotControlScheduler_Complete(&scheduler, 1U) ==
           ROBOT_CONTROL_SCHEDULER_INVALID);
    assert(RobotControlScheduler_Poll(&scheduler, 1000U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(RobotControlScheduler_Poll(&scheduler, 1001U) ==
           ROBOT_CONTROL_SCHEDULER_INVALID);
    assert(RobotControlScheduler_Complete(&scheduler, 1050U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
}


static void test_background_budget_defers_observers_near_deadline(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0U, 1000U, 100U) == 1U);

    assert(RobotControlScheduler_HasBackgroundBudget(&scheduler, 500U, 250U) == 1U);
    assert(RobotControlScheduler_HasBackgroundBudget(&scheduler, 750U, 250U) == 0U);
    assert(RobotControlScheduler_HasBackgroundBudget(&scheduler, 751U, 250U) == 0U);

    assert(RobotControlScheduler_Poll(&scheduler, 1000U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(RobotControlScheduler_HasBackgroundBudget(&scheduler, 1100U, 100U) == 0U);
    assert(RobotControlScheduler_Complete(&scheduler, 1100U) ==
           ROBOT_CONTROL_SCHEDULER_DUE);

    assert(RobotControlScheduler_HasBackgroundBudget(&scheduler, 1749U, 250U) == 1U);
    assert(RobotControlScheduler_HasBackgroundBudget(&scheduler, 1750U, 250U) == 0U);
}

static void test_background_budget_is_wrap_safe_and_remains_available_after_fault(void)
{
    RobotControlScheduler scheduler;
    assert(RobotControlScheduler_Init(&scheduler, 0xFFFFFF00UL, 500U, 50U) == 1U);

    /* Deadline is 0x000000F4; 256 us remain before it across counter wrap. */
    assert(RobotControlScheduler_HasBackgroundBudget(
        &scheduler, 0xFFFFFFF4UL, 250U) == 1U);
    assert(RobotControlScheduler_HasBackgroundBudget(
        &scheduler, 0xFFFFFFFFUL, 250U) == 0U);

    assert(RobotControlScheduler_Poll(&scheduler, 0x000000F4UL) ==
           ROBOT_CONTROL_SCHEDULER_DUE);
    assert(RobotControlScheduler_Complete(&scheduler, 0x00000108UL) ==
           ROBOT_CONTROL_SCHEDULER_DUE);

    assert(RobotControlScheduler_Poll(&scheduler, 0x00000500UL) ==
           ROBOT_CONTROL_SCHEDULER_OVERRUN);
    assert(RobotControlScheduler_HasBackgroundBudget(
        &scheduler, 0x00000501UL, 0xFFFFFFFFUL) == 1U);
}

int main(void)
{
    test_configuration_is_explicit_and_bounded();
    test_fixed_phase_and_no_catchup_burst();
    test_late_start_latches_without_replaying();
    test_execution_overrun_latches();
    test_clock_wraparound();
    test_invalid_call_order();
    test_background_budget_defers_observers_near_deadline();
    test_background_budget_is_wrap_safe_and_remains_available_after_fault();
    puts("robot_control_scheduler: all tests passed");
    return 0;
}
