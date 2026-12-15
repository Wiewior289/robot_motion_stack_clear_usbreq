#include "robot_wheel_direction_tracker.h"

#include <limits.h>
#include <stddef.h>

void RobotWheelDirectionTracker_Init(RobotWheelDirectionTracker *tracker)
{
    if (tracker == NULL)
        return;

    tracker->last_change_timestamp_us = 0U;
    tracker->applied_direction = 0;
    tracker->change_seen = 0U;
}

uint8_t RobotWheelDirectionTracker_SetAppliedDirection(
    RobotWheelDirectionTracker *tracker,
    int8_t direction,
    uint32_t now_us)
{
    if ((tracker == NULL) ||
        ((direction != -1) && (direction != 0) && (direction != 1)))
        return 0U;

    if ((tracker->change_seen == 0U) ||
        (tracker->applied_direction != direction))
    {
        tracker->applied_direction = direction;
        tracker->last_change_timestamp_us = now_us;
        tracker->change_seen = 1U;
    }

    return 1U;
}

int8_t RobotWheelDirectionTracker_GetStableDirection(
    const RobotWheelDirectionTracker *tracker,
    uint32_t last_edge_timestamp_us,
    uint32_t pulse_period_us)
{
    uint32_t elapsed_since_change;

    if ((tracker == NULL) || (tracker->change_seen == 0U) ||
        ((tracker->applied_direction != -1) &&
         (tracker->applied_direction != 1)) ||
        (pulse_period_us == 0U) ||
        (pulse_period_us > (uint32_t)INT32_MAX))
        return 0;

    /*
     * Unsigned subtraction handles TIM2 wrap. A value above INT32_MAX means
     * the recorded transition is after this edge, or ordering is ambiguous.
     */
    elapsed_since_change =
        last_edge_timestamp_us - tracker->last_change_timestamp_us;

    if (elapsed_since_change > (uint32_t)INT32_MAX)
        return 0;

    /* The latest transition lies inside the measured pulse interval. */
    if (elapsed_since_change <= pulse_period_us)
        return 0;

    return tracker->applied_direction;
}
