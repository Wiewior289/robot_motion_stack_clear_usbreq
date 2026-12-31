#include "robot_application_router.h"
#include "robot_control_link_v1.h"
#include "robot_motion_config_v1.h"
#include "robot_motion_result_v2.h"

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

RobotMotionStatus RobotApplicationRouter_Classify(
    const uint8_t *payload,
    size_t payload_len,
    RobotApplicationRoute *out_route)
{
    uint16_t body_len;

    if ((payload == NULL) || (out_route == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;

    *out_route = ROBOT_APPLICATION_ROUTE_UNSUPPORTED;
    if ((payload_len < ROBOT_MOTION_HEADER_SIZE) ||
        (payload_len > ROBOT_MOTION_MAX_MESSAGE_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if (payload[0] != ROBOT_MOTION_SCHEMA_VERSION)
        return ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION;

    /* Common flags and reserved fields must be zero in application V1. */
    if ((payload[2] != 0U) || (payload[3] != 0U) ||
        (payload[6] != 0U) || (payload[7] != 0U))
        return ROBOT_MOTION_STATUS_BAD_HEADER;

    body_len = read_u16_le(payload + 4U);
    if ((size_t)body_len != (payload_len - ROBOT_MOTION_HEADER_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    switch (payload[1])
    {
        case ROBOT_MOTION_TYPE_IMU_BATCH:
            *out_route = ROBOT_APPLICATION_ROUTE_IMU_BATCH;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_MOTION_TYPE_CONFIG_COMMAND:
            *out_route = ROBOT_APPLICATION_ROUTE_CONFIG_COMMAND;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_CONTROL_TYPE_HEARTBEAT:
            *out_route = ROBOT_APPLICATION_ROUTE_HEARTBEAT;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_CONTROL_TYPE_MOTION_COMMAND:
            *out_route = ROBOT_APPLICATION_ROUTE_MOTION_COMMAND;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_CONTROL_TYPE_PERIPHERAL_COMMAND:
            *out_route = ROBOT_APPLICATION_ROUTE_PERIPHERAL_COMMAND;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_CONTROL_TYPE_DRIVE_PRESET:
            *out_route = ROBOT_APPLICATION_ROUTE_DRIVE_PRESET;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY_REQUEST:
            *out_route = ROBOT_APPLICATION_ROUTE_PLATFORM_TELEMETRY_REQUEST;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_APPLICATION_TYPE_SERVICE_TIMING_REQUEST:
            *out_route = ROBOT_APPLICATION_ROUTE_SERVICE_TIMING_REQUEST;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_APPLICATION_TYPE_BENCH_CONTROL_COMMAND:
            *out_route = ROBOT_APPLICATION_ROUTE_BENCH_CONTROL_COMMAND;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_APPLICATION_TYPE_TRACTION_STARTUP_DUTY_COMMAND:
            *out_route = ROBOT_APPLICATION_ROUTE_TRACTION_STARTUP_DUTY_COMMAND;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_APPLICATION_TYPE_MOTION_DIAGNOSTIC_REQUEST:
            *out_route = ROBOT_APPLICATION_ROUTE_MOTION_DIAGNOSTIC_REQUEST;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_APPLICATION_TYPE_VISION_EVENT:
            *out_route = ROBOT_APPLICATION_ROUTE_RESERVED;
            return ROBOT_MOTION_STATUS_OK;
        case ROBOT_MOTION_TYPE_MOTION_RESULT:
        case ROBOT_CONTROL_TYPE_MOTION_STATUS:
        case ROBOT_CONTROL_TYPE_PERIPHERAL_STATUS:
        case ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY:
        case ROBOT_APPLICATION_TYPE_SERVICE_TIMING_RESPONSE:
        case ROBOT_APPLICATION_TYPE_BENCH_CONTROL_RESPONSE:
        case ROBOT_APPLICATION_TYPE_MOTION_DIAGNOSTIC_RESPONSE:
        case ROBOT_APPLICATION_TYPE_TRACTION_STARTUP_DUTY_RESPONSE:
        case ROBOT_MOTION_TYPE_CONFIG_RESPONSE:
        case ROBOT_MOTION_TYPE_MOTION_RESULT_V2:
        case ROBOT_MOTION_TYPE_MOTION_RESULT_V2_DIAGNOSTIC:
            *out_route = ROBOT_APPLICATION_ROUTE_RESPONSE_ONLY;
            return ROBOT_MOTION_STATUS_OK;
        default:
            return ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE;
    }
}
