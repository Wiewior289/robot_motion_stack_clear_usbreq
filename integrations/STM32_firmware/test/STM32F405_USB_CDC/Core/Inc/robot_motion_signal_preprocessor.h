#ifndef ROBOT_MOTION_SIGNAL_PREPROCESSOR_H
#define ROBOT_MOTION_SIGNAL_PREPROCESSOR_H

#include <stdint.h>
#include "robot_motion_payload_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Converts an Android raw accelerometer record to a gravity-compensated
 * sample when a fresh GRAVITY record is available. If GRAVITY is stale or
 * absent, only the uncalibrated sensor bias is removed; the caller must treat
 * the result as legacy raw-acceleration fallback, not as true linear accel.
 */
uint8_t RobotMotionSignal_PrepareRawAcceleration(
    const RobotMotionImuRecord *record,
    const float gravity[3],
    uint64_t gravity_timestamp_ns,
    uint8_t gravity_valid,
    uint64_t now_event_timestamp_ns,
    float out_sample[3],
    uint8_t *out_gravity_compensated);

#ifdef __cplusplus
}
#endif
#endif
