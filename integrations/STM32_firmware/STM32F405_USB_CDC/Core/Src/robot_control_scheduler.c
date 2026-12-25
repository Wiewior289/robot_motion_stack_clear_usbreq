#include "robot_control_scheduler.h"
#include <stddef.h>
#include <string.h>
uint8_t RobotControlScheduler_Init(RobotControlScheduler *scheduler,
    uint32_t now_us, uint32_t period_us, uint32_t max_start_lateness_us)
{
    if ((scheduler == NULL) || (period_us == 0U) ||
        (period_us >= 0x80000000UL) || (max_start_lateness_us >= period_us))
        return 0U;
    (void)memset(scheduler, 0, sizeof(*scheduler));
    scheduler->period_us = period_us;
    scheduler->max_start_lateness_us = max_start_lateness_us;
    scheduler->next_deadline_us = now_us + period_us;
    scheduler->initialized = 1U;
    return 1U;
}
RobotControlSchedulerResult RobotControlScheduler_Poll(
    RobotControlScheduler *scheduler, uint32_t now_us)
{
    uint32_t lateness_us;
    if ((scheduler == NULL) || (scheduler->initialized == 0U))
        return ROBOT_CONTROL_SCHEDULER_INVALID;
    if (scheduler->fault_latched != 0U)
        return ROBOT_CONTROL_SCHEDULER_OVERRUN;
    if (scheduler->cycle_active != 0U)
        return ROBOT_CONTROL_SCHEDULER_INVALID;
    if ((int32_t)(now_us - scheduler->next_deadline_us) < 0)
        return ROBOT_CONTROL_SCHEDULER_NOT_DUE;
    lateness_us = now_us - scheduler->next_deadline_us;
    if (lateness_us > scheduler->max_start_lateness_us) {
        scheduler->missed_deadline_count++;
        scheduler->fault_latched = 1U;
        return ROBOT_CONTROL_SCHEDULER_OVERRUN;
    }
    scheduler->cycle_started_us = now_us;
    scheduler->cycle_active = 1U;
    scheduler->next_deadline_us += scheduler->period_us;
    return ROBOT_CONTROL_SCHEDULER_DUE;
}
RobotControlSchedulerResult RobotControlScheduler_Complete(
    RobotControlScheduler *scheduler, uint32_t now_us)
{
    uint32_t execution_us;
    if ((scheduler == NULL) || (scheduler->initialized == 0U) ||
        (scheduler->cycle_active == 0U))
        return ROBOT_CONTROL_SCHEDULER_INVALID;
    execution_us = now_us - scheduler->cycle_started_us;
    scheduler->cycle_active = 0U;
    if (execution_us > scheduler->max_execution_us)
        scheduler->max_execution_us = execution_us;
    if (execution_us > scheduler->period_us) {
        scheduler->execution_overrun_count++;
        scheduler->fault_latched = 1U;
        return ROBOT_CONTROL_SCHEDULER_OVERRUN;
    }
    return ROBOT_CONTROL_SCHEDULER_DUE;
}

uint8_t RobotControlScheduler_HasBackgroundBudget(
    const RobotControlScheduler *scheduler,
    uint32_t now_us,
    uint32_t min_slack_us)
{
    int32_t time_to_deadline;

    if ((scheduler == NULL) || (scheduler->initialized == 0U) ||
        (scheduler->cycle_active != 0U))
        return 0U;

    /*
     * Once fault-latched, the scheduler has deliberately stopped issuing
     * motion cycles. Low-priority diagnostics and peripheral recovery remain
     * serviceable; they must not be stranded by the fault latch itself.
     */
    if (scheduler->fault_latched != 0U)
        return 1U;

    if (min_slack_us >= scheduler->period_us)
        return 0U;

    time_to_deadline =
        (int32_t)(scheduler->next_deadline_us - now_us);
    return (time_to_deadline > (int32_t)min_slack_us) ? 1U : 0U;
}
