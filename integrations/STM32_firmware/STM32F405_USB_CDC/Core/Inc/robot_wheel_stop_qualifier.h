#ifndef ROBOT_WHEEL_STOP_QUALIFIER_H
#define ROBOT_WHEEL_STOP_QUALIFIER_H

#include <stdint.h>
#include "robot_wheel_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_WHEEL_STOP_UNKNOWN = 0U,
    ROBOT_WHEEL_STOP_NOT_QUIET,
    ROBOT_WHEEL_STOP_QUIET,
    ROBOT_WHEEL_STOP_INVALID
} RobotWheelStopQualifierStatus;

typedef struct
{
    uint32_t counts_per_revolution;
    uint32_t wheel_circumference_um;
    uint32_t max_qualified_speed_mm_s;
    uint32_t min_coast_quiet_us;
} RobotWheelStopQualifierConfig;

typedef struct
{
    uint32_t coast_started_us;
    uint32_t last_pulse_timestamp_us;
    uint32_t last_pulse_count;
    uint32_t required_no_pulse_us;
    RobotWheelStopQualifierStatus status;
    uint8_t armed;
} RobotWheelStopQualifier;

uint8_t RobotWheelStopQualifier_ValidateConfig(
    const RobotWheelStopQualifierConfig *config);

/*
 * Starts a new quiet qualification window from an atomic encoder snapshot.
 * Requires at least one previously observed pulse; no-edge-at-start is UNKNOWN.
 * Call only after the H-bridge coast operation has succeeded.
 */
uint8_t RobotWheelStopQualifier_BeginCoast(
    RobotWheelStopQualifier *qualifier,
    const RobotWheelStopQualifierConfig *config,
    const RobotWheelEncoderSnapshot *snapshot,
    RobotWheelEncoderId wheel);

/* Updates the low-speed qualification from a later atomic encoder snapshot. */
RobotWheelStopQualifierStatus RobotWheelStopQualifier_Update(
    RobotWheelStopQualifier *qualifier,
    const RobotWheelEncoderSnapshot *snapshot,
    RobotWheelEncoderId wheel);

#ifdef __cplusplus
}
#endif

#endif
