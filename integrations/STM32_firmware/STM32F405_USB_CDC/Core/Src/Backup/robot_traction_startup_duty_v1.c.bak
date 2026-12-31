#include "robot_traction_startup_duty_v1.h"
#include "robot_motion_payload_v1.h"

#include <string.h>

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint8_t header_valid(
    const uint8_t *payload, size_t length, uint8_t type, uint16_t body_size)
{
    if ((payload == NULL) ||
        (length != (size_t)ROBOT_TRACTION_STARTUP_DUTY_V1_HEADER_SIZE + body_size) ||
        (payload[0] != ROBOT_MOTION_SCHEMA_VERSION) ||
        (payload[1] != type) ||
        (payload[2] != 0U) || (payload[3] != 0U) ||
        (get_u16(payload + 4U) != body_size) ||
        (payload[6] != 0U) || (payload[7] != 0U))
    {
        return 0U;
    }
    return 1U;
}

static uint8_t response_fields_valid(const RobotTractionStartupDutyV1Response *r)
{
    uint8_t reason_valid =
        ((r->reason <= ROBOT_TRACTION_STARTUP_DUTY_REASON_PLATFORM_FAULT) ||
         (r->reason == ROBOT_TRACTION_STARTUP_DUTY_REASON_HANDLER_UNAVAILABLE)) ?
        1U : 0U;

    if ((r->result > ROBOT_TRACTION_STARTUP_DUTY_RESULT_ACCEPTED) ||
        (reason_valid == 0U) ||
        (r->controller_state > 5U) ||
        (r->armed > 1U) ||
        (r->requested_left_permille > ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE) ||
        (r->requested_right_permille > ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE) ||
        (r->applied_left_permille > ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE) ||
        (r->applied_right_permille > ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE) ||
        ((r->result == ROBOT_TRACTION_STARTUP_DUTY_RESULT_ACCEPTED) &&
         (r->reason != ROBOT_TRACTION_STARTUP_DUTY_REASON_NONE)) ||
        ((r->result == ROBOT_TRACTION_STARTUP_DUTY_RESULT_REJECTED) &&
         (r->reason == ROBOT_TRACTION_STARTUP_DUTY_REASON_NONE)))
    {
        return 0U;
    }
    return 1U;
}

uint8_t RobotTractionStartupDutyV1_DecodeCommand(
    const uint8_t *payload,
    size_t payload_len,
    RobotTractionStartupDutyV1Command *out_command)
{
    RobotTractionStartupDutyV1Command command;

    if ((out_command == NULL) ||
        (header_valid(payload, payload_len,
            ROBOT_TRACTION_STARTUP_DUTY_V1_COMMAND_TYPE,
            ROBOT_TRACTION_STARTUP_DUTY_V1_COMMAND_BODY_SIZE) == 0U))
    {
        return 0U;
    }

    command.message_id = get_u32(payload + 8U);
    command.request_id = get_u32(payload + 12U);
    command.left_permille = get_u16(payload + 16U);
    command.right_permille = get_u16(payload + 18U);

    if ((command.left_permille > ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE) ||
        (command.right_permille > ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE))
    {
        return 0U;
    }

    *out_command = command;
    return 1U;
}

uint8_t RobotTractionStartupDutyV1_EncodeResponse(
    const RobotTractionStartupDutyV1Response *response,
    uint8_t *out_payload,
    size_t out_capacity,
    size_t *out_length)
{
    if ((response == NULL) || (out_payload == NULL) || (out_length == NULL) ||
        (out_capacity < ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_SIZE) ||
        (response_fields_valid(response) == 0U))
    {
        return 0U;
    }

    (void)memset(out_payload, 0, ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_SIZE);
    out_payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out_payload[1] = ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_TYPE;
    put_u16(out_payload + 4U, ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_BODY_SIZE);
    put_u32(out_payload + 8U, response->message_id);
    put_u32(out_payload + 12U, response->in_reply_to_message_id);
    put_u32(out_payload + 16U, response->request_id);
    out_payload[20] = response->result;
    out_payload[21] = response->reason;
    out_payload[22] = response->controller_state;
    out_payload[23] = response->armed;
    put_u16(out_payload + 24U, response->requested_left_permille);
    put_u16(out_payload + 26U, response->requested_right_permille);
    put_u16(out_payload + 28U, response->applied_left_permille);
    put_u16(out_payload + 30U, response->applied_right_permille);
    put_u32(out_payload + 32U, response->fault_flags);
    *out_length = ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_SIZE;
    return 1U;
}

uint8_t RobotTractionStartupDutyV1_DecodeResponse(
    const uint8_t *payload,
    size_t payload_len,
    RobotTractionStartupDutyV1Response *out_response)
{
    RobotTractionStartupDutyV1Response response;

    if ((out_response == NULL) ||
        (header_valid(payload, payload_len,
            ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_TYPE,
            ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_BODY_SIZE) == 0U))
    {
        return 0U;
    }

    (void)memset(&response, 0, sizeof(response));
    response.message_id = get_u32(payload + 8U);
    response.in_reply_to_message_id = get_u32(payload + 12U);
    response.request_id = get_u32(payload + 16U);
    response.result = payload[20];
    response.reason = payload[21];
    response.controller_state = payload[22];
    response.armed = payload[23];
    response.requested_left_permille = get_u16(payload + 24U);
    response.requested_right_permille = get_u16(payload + 26U);
    response.applied_left_permille = get_u16(payload + 28U);
    response.applied_right_permille = get_u16(payload + 30U);
    response.fault_flags = get_u32(payload + 32U);

    if (response_fields_valid(&response) == 0U)
    {
        return 0U;
    }

    *out_response = response;
    return 1U;
}
