#ifndef ROBOT_TRACTION_STARTUP_DUTY_V1_H
#define ROBOT_TRACTION_STARTUP_DUTY_V1_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define ROBOT_TRACTION_STARTUP_DUTY_V1_COMMAND_TYPE 0x1DU
#define ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_TYPE 0x1EU
#define ROBOT_TRACTION_STARTUP_DUTY_V1_HEADER_SIZE 12U
#define ROBOT_TRACTION_STARTUP_DUTY_V1_COMMAND_BODY_SIZE 8U
#define ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_BODY_SIZE 24U
#define ROBOT_TRACTION_STARTUP_DUTY_V1_COMMAND_SIZE 20U
#define ROBOT_TRACTION_STARTUP_DUTY_V1_RESPONSE_SIZE 36U
#define ROBOT_TRACTION_STARTUP_DUTY_V1_MAX_DUTY_PERMILLE 1000U
#define ROBOT_TRACTION_STARTUP_DUTY_V1_DEFAULT_DUTY 200U
typedef enum {
 ROBOT_TRACTION_STARTUP_DUTY_RESULT_REJECTED=0U,
 ROBOT_TRACTION_STARTUP_DUTY_RESULT_ACCEPTED=1U
} RobotTractionStartupDutyV1Result;
typedef enum {
 ROBOT_TRACTION_STARTUP_DUTY_REASON_NONE=0U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_INITIALIZED=1U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_SAFE_STATE=2U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_ARMED=3U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_STOP_IN_PROGRESS=4U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_FAULT_LATCHED=5U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_STOPPED=6U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_BAD_DUTY=7U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_PLATFORM_FAULT=8U,
 ROBOT_TRACTION_STARTUP_DUTY_REASON_HANDLER_UNAVAILABLE=0xFFU
} RobotTractionStartupDutyV1Reason;
typedef struct {
 uint32_t message_id, request_id;
 uint16_t left_permille, right_permille;
} RobotTractionStartupDutyV1Command;
typedef struct {
 uint32_t message_id, in_reply_to_message_id, request_id;
 uint8_t result, reason, controller_state, armed;
 uint16_t requested_left_permille, requested_right_permille;
 uint16_t applied_left_permille, applied_right_permille;
 uint32_t fault_flags;
} RobotTractionStartupDutyV1Response;
uint8_t RobotTractionStartupDutyV1_DecodeCommand(
 const uint8_t *payload,size_t payload_len,
 RobotTractionStartupDutyV1Command *out_command);
uint8_t RobotTractionStartupDutyV1_EncodeResponse(
 const RobotTractionStartupDutyV1Response *response,
 uint8_t *out_payload,size_t out_capacity,size_t *out_length);
uint8_t RobotTractionStartupDutyV1_DecodeResponse(
 const uint8_t *payload,size_t payload_len,
 RobotTractionStartupDutyV1Response *out_response);
#ifdef __cplusplus
}
#endif
#endif
