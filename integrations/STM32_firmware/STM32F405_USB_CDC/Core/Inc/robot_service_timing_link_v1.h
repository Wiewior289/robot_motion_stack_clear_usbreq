#ifndef ROBOT_SERVICE_TIMING_LINK_V1_H
#define ROBOT_SERVICE_TIMING_LINK_V1_H

#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"
#include "robot_service_timing_probe.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_SERVICE_TIMING_TYPE_REQUEST  0x17U
#define ROBOT_SERVICE_TIMING_TYPE_RESPONSE 0x18U
#define ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT 0x01U
#define ROBOT_SERVICE_TIMING_OPERATION_RESET    0x02U
#define ROBOT_SERVICE_TIMING_RESULT_OK             0x00U
#define ROBOT_SERVICE_TIMING_RESULT_RESET_SCHEDULED 0x01U
#define ROBOT_SERVICE_TIMING_REQUEST_BODY_SIZE 4U
#define ROBOT_SERVICE_TIMING_RESPONSE_BODY_SIZE 32U
#define ROBOT_SERVICE_TIMING_REQUEST_WIRE_SIZE 16U
#define ROBOT_SERVICE_TIMING_RESPONSE_WIRE_SIZE 44U

typedef struct
{
    uint32_t message_id;
    uint8_t operation;
} RobotServiceTimingRequest;

typedef struct
{
    uint32_t message_id;
    uint32_t in_reply_to_message_id;
    uint8_t operation;
    uint8_t result;
    RobotServiceTimingProbeSnapshot snapshot;
} RobotServiceTimingResponse;

RobotMotionStatus RobotServiceTimingLinkV1_DecodeRequest(
    const uint8_t *data, size_t length, RobotServiceTimingRequest *out_request);
RobotMotionStatus RobotServiceTimingLinkV1_EncodeRequest(
    const RobotServiceTimingRequest *request, uint8_t *out_data,
    size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotServiceTimingLinkV1_DecodeResponse(
    const uint8_t *data, size_t length, RobotServiceTimingResponse *out_response);
RobotMotionStatus RobotServiceTimingLinkV1_EncodeResponse(
    const RobotServiceTimingResponse *response, uint8_t *out_data,
    size_t out_capacity, size_t *out_length);

#ifdef __cplusplus
}
#endif
#endif
