#ifndef ROBOT_APPLICATION_ROUTER_H
#define ROBOT_APPLICATION_ROUTER_H
#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Message IDs with a contract but no current application handler. */
#define ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY_REQUEST 0x15U
#define ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY         0x16U
#define ROBOT_APPLICATION_TYPE_SERVICE_TIMING_REQUEST     0x17U
#define ROBOT_APPLICATION_TYPE_SERVICE_TIMING_RESPONSE    0x18U
#define ROBOT_APPLICATION_TYPE_BENCH_CONTROL_COMMAND      0x19U
#define ROBOT_APPLICATION_TYPE_BENCH_CONTROL_RESPONSE     0x1AU
#define ROBOT_APPLICATION_TYPE_VISION_EVENT               0x20U

typedef enum
{
    ROBOT_APPLICATION_ROUTE_UNSUPPORTED = 0U,
    ROBOT_APPLICATION_ROUTE_IMU_BATCH,
    ROBOT_APPLICATION_ROUTE_CONFIG_COMMAND,
    ROBOT_APPLICATION_ROUTE_HEARTBEAT,
    ROBOT_APPLICATION_ROUTE_MOTION_COMMAND,
    ROBOT_APPLICATION_ROUTE_PERIPHERAL_COMMAND,
    ROBOT_APPLICATION_ROUTE_DRIVE_PRESET,
    ROBOT_APPLICATION_ROUTE_PLATFORM_TELEMETRY_REQUEST,
    ROBOT_APPLICATION_ROUTE_SERVICE_TIMING_REQUEST,
    ROBOT_APPLICATION_ROUTE_BENCH_CONTROL_COMMAND,
    ROBOT_APPLICATION_ROUTE_RESERVED,
    ROBOT_APPLICATION_ROUTE_RESPONSE_ONLY
} RobotApplicationRoute;

/* Validates the common 12-byte header and classifies message type/direction.
 * Message-specific body validation remains with each codec/handler. */
RobotMotionStatus RobotApplicationRouter_Classify(
    const uint8_t *payload,
    size_t payload_len,
    RobotApplicationRoute *out_route);

#ifdef __cplusplus
}
#endif
#endif
