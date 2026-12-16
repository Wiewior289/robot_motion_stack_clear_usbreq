#ifndef ROBOT_CONTROL_SCHEDULER_H
#define ROBOT_CONTROL_SCHEDULER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_CONTROL_SCHEDULER_NOT_DUE = 0U,
    ROBOT_CONTROL_SCHEDULER_DUE,
    ROBOT_CONTROL_SCHEDULER_OVERRUN,
    ROBOT_CONTROL_SCHEDULER_INVALID
} RobotControlSchedulerResult;

typedef struct
{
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

/*
 * Fixed-phase cooperative scheduler.
 *
 * All time values are from one monotonic 32-bit microsecond clock. The
 * configured period and all compared intervals must remain below 2^31 us.
 * A late cycle is never replayed in a catch-up burst. Any start lateness above
 * the configured tolerance, or any cycle execution longer than its period,
 * latches an overrun until the scheduler is reinitialized.
 *
 * period_us == 0 is invalid: no implicit/default control frequency exists.
 */
uint8_t RobotControlScheduler_Init(
    RobotControlScheduler *scheduler,
    uint32_t now_us,
    uint32_t period_us,
    uint32_t max_start_lateness_us);

/* Poll once per main-loop pass. DUE must be paired with Complete(). */
RobotControlSchedulerResult RobotControlScheduler_Poll(
    RobotControlScheduler *scheduler,
    uint32_t now_us);

/* Call after the scheduled control step has returned. */
RobotControlSchedulerResult RobotControlScheduler_Complete(
    RobotControlScheduler *scheduler,
    uint32_t now_us);

#ifdef __cplusplus
}
#endif

#endif
