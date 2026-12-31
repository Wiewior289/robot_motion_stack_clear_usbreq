#include "robot_service_timing_link_v1.h"

#include <string.h>

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}

static void write_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static RobotMotionStatus check_header(const uint8_t *d, size_t n,
                                      uint8_t type, uint16_t body)
{
    if (d == NULL) return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    if (n != (ROBOT_MOTION_HEADER_SIZE + body))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if (d[0] != ROBOT_MOTION_SCHEMA_VERSION)
        return ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION;
    if (d[1] != type) return ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE;
    if (d[2] || d[3] || d[6] || d[7])
        return ROBOT_MOTION_STATUS_BAD_HEADER;
    if (read_u16(d + 4U) != body)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotServiceTimingLinkV1_DecodeRequest(
    const uint8_t *data, size_t length, RobotServiceTimingRequest *out)
{
    RobotMotionStatus s;
    if ((data == NULL) || (out == NULL)) return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    s = check_header(data, length, ROBOT_SERVICE_TIMING_TYPE_REQUEST,
                     ROBOT_SERVICE_TIMING_REQUEST_BODY_SIZE);
    if (s != ROBOT_MOTION_STATUS_OK) return s;
    if ((data[13] != 0U) || (data[14] != 0U) || (data[15] != 0U))
        return ROBOT_MOTION_STATUS_BAD_HEADER;
    if ((data[12] != ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT) &&
        (data[12] != ROBOT_SERVICE_TIMING_OPERATION_RESET))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    out->message_id = read_u32(data + 8U);
    out->operation = data[12];
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotServiceTimingLinkV1_EncodeRequest(
    const RobotServiceTimingRequest *r, uint8_t *out, size_t cap, size_t *len)
{
    if ((r == NULL) || (out == NULL) || (len == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *len = 0U;
    if ((r->operation != ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT) &&
        (r->operation != ROBOT_SERVICE_TIMING_OPERATION_RESET))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (cap < ROBOT_SERVICE_TIMING_REQUEST_WIRE_SIZE)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    (void)memset(out, 0, ROBOT_SERVICE_TIMING_REQUEST_WIRE_SIZE);
    out[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out[1] = ROBOT_SERVICE_TIMING_TYPE_REQUEST;
    write_u16(out + 4U, ROBOT_SERVICE_TIMING_REQUEST_BODY_SIZE);
    write_u32(out + 8U, r->message_id);
    out[12] = r->operation;
    *len = ROBOT_SERVICE_TIMING_REQUEST_WIRE_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotServiceTimingLinkV1_DecodeResponse(
    const uint8_t *data, size_t length, RobotServiceTimingResponse *out)
{
    RobotMotionStatus s;
    const uint8_t *b;
    if ((data == NULL) || (out == NULL)) return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    s = check_header(data, length, ROBOT_SERVICE_TIMING_TYPE_RESPONSE,
                     ROBOT_SERVICE_TIMING_RESPONSE_BODY_SIZE);
    if (s != ROBOT_MOTION_STATUS_OK) return s;
    b = data + ROBOT_MOTION_HEADER_SIZE;
    if (read_u16(b + 6U) != 0U) return ROBOT_MOTION_STATUS_BAD_HEADER;
    if ((b[4] != ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT) &&
        (b[4] != ROBOT_SERVICE_TIMING_OPERATION_RESET))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (((b[4] == ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT) &&
         (b[5] != ROBOT_SERVICE_TIMING_RESULT_OK)) ||
        ((b[4] == ROBOT_SERVICE_TIMING_OPERATION_RESET) &&
         (b[5] != ROBOT_SERVICE_TIMING_RESULT_RESET_SCHEDULED)))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    out->message_id = read_u32(data + 8U);
    out->in_reply_to_message_id = read_u32(b);
    out->operation = b[4];
    out->result = b[5];
    out->snapshot.sample_count = read_u32(b + 8U);
    out->snapshot.last_execution_us = read_u32(b + 12U);
    out->snapshot.max_execution_us = read_u32(b + 16U);
    out->snapshot.last_entry_interval_us = read_u32(b + 20U);
    out->snapshot.max_entry_interval_us = read_u32(b + 24U);
    out->snapshot.invalid_call_count = read_u32(b + 28U);
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotServiceTimingLinkV1_EncodeResponse(
    const RobotServiceTimingResponse *r, uint8_t *out, size_t cap, size_t *len)
{
    uint8_t *b;
    if ((r == NULL) || (out == NULL) || (len == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *len = 0U;
    if ((r->operation != ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT &&
         r->operation != ROBOT_SERVICE_TIMING_OPERATION_RESET) ||
        ((r->operation == ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT) &&
         (r->result != ROBOT_SERVICE_TIMING_RESULT_OK)) ||
        ((r->operation == ROBOT_SERVICE_TIMING_OPERATION_RESET) &&
         (r->result != ROBOT_SERVICE_TIMING_RESULT_RESET_SCHEDULED)))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (cap < ROBOT_SERVICE_TIMING_RESPONSE_WIRE_SIZE)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    (void)memset(out, 0, ROBOT_SERVICE_TIMING_RESPONSE_WIRE_SIZE);
    out[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out[1] = ROBOT_SERVICE_TIMING_TYPE_RESPONSE;
    write_u16(out + 4U, ROBOT_SERVICE_TIMING_RESPONSE_BODY_SIZE);
    write_u32(out + 8U, r->message_id);
    b = out + ROBOT_MOTION_HEADER_SIZE;
    write_u32(b, r->in_reply_to_message_id);
    b[4] = r->operation; b[5] = r->result;
    write_u32(b + 8U, r->snapshot.sample_count);
    write_u32(b + 12U, r->snapshot.last_execution_us);
    write_u32(b + 16U, r->snapshot.max_execution_us);
    write_u32(b + 20U, r->snapshot.last_entry_interval_us);
    write_u32(b + 24U, r->snapshot.max_entry_interval_us);
    write_u32(b + 28U, r->snapshot.invalid_call_count);
    *len = ROBOT_SERVICE_TIMING_RESPONSE_WIRE_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}
