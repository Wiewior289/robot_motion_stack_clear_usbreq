#include "robot_service_timing_link_v1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t request_golden[ROBOT_SERVICE_TIMING_REQUEST_WIRE_SIZE] = {
    0x01,0x17,0x00,0x00,0x04,0x00,0x00,0x00,
    0x44,0x33,0x22,0x11,0x01,0x00,0x00,0x00
};

static const uint8_t response_golden[ROBOT_SERVICE_TIMING_RESPONSE_WIRE_SIZE] = {
    0x01,0x18,0x00,0x00,0x20,0x00,0x00,0x00,
    0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,
    0x01,0x00,0x00,0x00,0x04,0x03,0x02,0x01,
    0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,
    0xCC,0xBB,0xAA,0x99,0x00,0xFF,0xEE,0xDD,
    0x0D,0x0C,0x0B,0x0A
};

int main(void)
{
    RobotServiceTimingRequest request;
    RobotServiceTimingResponse response;
    uint8_t encoded[ROBOT_SERVICE_TIMING_RESPONSE_WIRE_SIZE];
    size_t length = 0U;

    assert(RobotServiceTimingLinkV1_DecodeRequest(
        request_golden, sizeof(request_golden), &request) == ROBOT_MOTION_STATUS_OK);
    assert(request.message_id == 0x11223344U);
    assert(request.operation == ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT);
    assert(RobotServiceTimingLinkV1_EncodeRequest(
        &request, encoded, sizeof(encoded), &length) == ROBOT_MOTION_STATUS_OK);
    assert(length == sizeof(request_golden));
    assert(memcmp(encoded, request_golden, sizeof(request_golden)) == 0);

    assert(RobotServiceTimingLinkV1_DecodeResponse(
        response_golden, sizeof(response_golden), &response) == ROBOT_MOTION_STATUS_OK);
    assert(response.message_id == 0x55667788U);
    assert(response.in_reply_to_message_id == 0x11223344U);
    assert(response.snapshot.sample_count == 0x01020304U);
    assert(response.snapshot.last_execution_us == 0x11223344U);
    assert(response.snapshot.max_execution_us == 0x55667788U);
    assert(response.snapshot.last_entry_interval_us == 0x99AABBCCU);
    assert(response.snapshot.max_entry_interval_us == 0xDDEEFF00U);
    assert(response.snapshot.invalid_call_count == 0x0A0B0C0DU);
    assert(RobotServiceTimingLinkV1_EncodeResponse(
        &response, encoded, sizeof(encoded), &length) == ROBOT_MOTION_STATUS_OK);
    assert(length == sizeof(response_golden));
    assert(memcmp(encoded, response_golden, sizeof(response_golden)) == 0);

    request.operation = 0x7FU;
    assert(RobotServiceTimingLinkV1_EncodeRequest(
        &request, encoded, sizeof(encoded), &length) == ROBOT_MOTION_STATUS_BAD_RESULT);
    assert(RobotServiceTimingLinkV1_DecodeRequest(
        request_golden, sizeof(request_golden) - 1U, &request) ==
        ROBOT_MOTION_STATUS_BAD_LENGTH);

    (void)puts("robot service timing link V1 tests: PASS");
    return 0;
}
