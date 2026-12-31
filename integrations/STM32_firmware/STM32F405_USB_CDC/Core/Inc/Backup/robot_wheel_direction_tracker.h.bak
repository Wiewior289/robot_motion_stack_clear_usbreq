#ifndef ROBOT_WHEEL_DIRECTION_TRACKER_H
#define ROBOT_WHEEL_DIRECTION_TRACKER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint32_t last_change_timestamp_us;
    int8_t applied_direction;
    uint8_t change_seen;
} RobotWheelDirectionTracker;

/* Start with unknown/coast direction. */
void RobotWheelDirectionTracker_Init(RobotWheelDirectionTracker *tracker);

/*
 * Record a change in the adapter-confirmed applied H-bridge direction.
 * direction must be -1, 0 (coast/unknown), or +1.
 * Repeated observations of the same direction do not move the epoch.
 */
uint8_t RobotWheelDirectionTracker_SetAppliedDirection(
    RobotWheelDirectionTracker *tracker,
    int8_t direction,
    uint32_t now_us);

/*
 * Return a signed direction only if the most recent direction transition
 * is strictly before the pulse interval [last_edge_timestamp-period,
 * last_edge_timestamp]. A transition inside the interval or after its
 * ending edge makes the interval ambiguous and returns zero.
 *
 * The pulse interval must be nonzero and <= INT32_MAX. This deliberately
 * rejects ambiguous uint32 timestamp ordering rather than guessing.
 */
int8_t RobotWheelDirectionTracker_GetStableDirection(
    const RobotWheelDirectionTracker *tracker,
    uint32_t last_edge_timestamp_us,
    uint32_t pulse_period_us);

#ifdef __cplusplus
}
#endif

#endif
