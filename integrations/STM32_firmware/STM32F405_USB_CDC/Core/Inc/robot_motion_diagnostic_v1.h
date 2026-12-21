#ifndef ROBOT_MOTION_DIAGNOSTIC_V1_H
#define ROBOT_MOTION_DIAGNOSTIC_V1_H

#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_MOTION_DIAG_TYPE_REQUEST  0x1BU
#define ROBOT_MOTION_DIAG_TYPE_RESPONSE 0x1CU
#define ROBOT_MOTION_DIAG_REQUEST_BODY_SIZE 4U
#define ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE 20U
#define ROBOT_MOTION_DIAG_RECORD_SIZE 32U
#define ROBOT_MOTION_DIAG_MAX_RECORDS 8U
#define ROBOT_MOTION_DIAG_RING_CAPACITY 128U
#define ROBOT_MOTION_DIAG_RESPONSE_MAX_SIZE (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE + ROBOT_MOTION_DIAG_MAX_RECORDS * ROBOT_MOTION_DIAG_RECORD_SIZE)

typedef struct {
    uint32_t record_sequence;
    uint32_t stm32_timestamp_us;
    uint16_t event_code;
    uint8_t source_id;
    uint8_t event_flags;
    uint32_t command_id;
    int32_t arg0;
    int32_t arg1;
    uint32_t arg2;
    uint32_t arg3;
} RobotMotionDiagnosticRecord;

typedef struct {
    uint16_t head;
    uint16_t tail;
    uint16_t count;
    uint16_t reserved;
    uint32_t next_sequence;
    uint32_t total_drops;
    uint8_t overflow_seen;
    uint8_t reserved_flags[3];
    RobotMotionDiagnosticRecord records[ROBOT_MOTION_DIAG_RING_CAPACITY];
} RobotMotionDiagnosticRing;

typedef struct {
    uint8_t max_records;
    uint32_t message_id;
} RobotMotionDiagnosticRequest;

void RobotMotionDiagnosticRing_Init(RobotMotionDiagnosticRing *ring);
uint8_t RobotMotionDiagnosticRing_Push(RobotMotionDiagnosticRing *ring,
                                       uint32_t timestamp_us, uint16_t event_code,
                                       uint8_t source_id, uint8_t event_flags,
                                       uint32_t command_id, int32_t arg0, int32_t arg1,
                                       uint32_t arg2, uint32_t arg3);
uint8_t RobotMotionDiagnosticV1_DecodeRequest(const uint8_t *payload, size_t length,
                                               RobotMotionDiagnosticRequest *out);
uint8_t RobotMotionDiagnosticV1_EncodeResponse(
    RobotMotionDiagnosticRing *ring, const RobotMotionDiagnosticRequest *request,
    uint32_t response_message_id, uint8_t *out, size_t capacity, size_t *out_length);

#ifdef __cplusplus
}
#endif
#endif
