#ifndef ROBOT_CONTROL_SCHEDULER_H
#define ROBOT_CONTROL_SCHEDULER_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    ROBOT_CONTROL_SCHEDULER_NOT_DUE = 0U,
    ROBOT_CONTROL_SCHEDULER_DUE,
    ROBOT_CONTROL_SCHEDULER_OVERRUN,
    ROBOT_CONTROL_SCHEDULER_INVALID
} RobotControlSchedulerResult;
typedef struct {
    uint32_t period_us;
    uint32_t max_start_lateness_us;
    uint32_t next_deadline_us;
    uint32_t cycle_started_us;
    uint32_t max_execution_us;
    uint32_t missed_deadline_count;
    uint32_t execution_overrun_count;
    uint8_t initialized;
    uint8_t cycle_active;
    uint8_t fault_latched;
} RobotControlScheduler;
/* Fixed-phase, non-catch-up scheduler. All intervals must be < 2^31 us.
 * Zero period is invalid; no default control frequency is implied.
 * A late start or execution longer than period latches an overrun. */
uint8_t RobotControlScheduler_Init(RobotControlScheduler *scheduler,
    uint32_t now_us, uint32_t period_us, uint32_t max_start_lateness_us);
RobotControlSchedulerResult RobotControlScheduler_Poll(
    RobotControlScheduler *scheduler, uint32_t now_us);
RobotControlSchedulerResult RobotControlScheduler_Complete(
    RobotControlScheduler *scheduler, uint32_t now_us);
/*
 * Low-priority observers may run only when the next fixed-phase deadline has
 * more than min_slack_us remaining. After a latched scheduler fault no motion
 * deadline remains active, so background diagnostics/recovery may proceed.
 */
uint8_t RobotControlScheduler_HasBackgroundBudget(
    const RobotControlScheduler *scheduler,
    uint32_t now_us,
    uint32_t min_slack_us);
#ifdef __cplusplus
}
#endif
#endif
