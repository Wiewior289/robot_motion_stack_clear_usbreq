#ifndef ROBOT_CONTROL_LINK_V1_H
#define ROBOT_CONTROL_LINK_V1_H

#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_CONTROL_TYPE_MOTION_STATUS  0x03U
#define ROBOT_CONTROL_TYPE_HEARTBEAT      0x10U
#define ROBOT_CONTROL_TYPE_MOTION_COMMAND 0x11U
#define ROBOT_CONTROL_TYPE_DRIVE_PRESET      0x14U
#define ROBOT_CONTROL_TYPE_PERIPHERAL_COMMAND 0x12U
#define ROBOT_CONTROL_TYPE_PERIPHERAL_STATUS  0x13U

#define ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE 16U
#define ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE  20U
#define ROBOT_CONTROL_HEARTBEAT_BODY_SIZE       8U
#define ROBOT_CONTROL_DRIVE_PRESET_BODY_SIZE      8U
#define ROBOT_CONTROL_PERIPHERAL_COMMAND_BODY_SIZE 8U
#define ROBOT_CONTROL_PERIPHERAL_STATUS_BODY_SIZE 16U

#define ROBOT_CONTROL_COMMAND_SET_MOTION 0x01U
#define ROBOT_CONTROL_COMMAND_STOP       0x02U

#define ROBOT_CONTROL_DRIVE_PRESET_FORWARD    0x01U
#define ROBOT_CONTROL_DRIVE_PRESET_BACKWARD   0x02U
#define ROBOT_CONTROL_DRIVE_PRESET_TURN_LEFT  0x03U
#define ROBOT_CONTROL_DRIVE_PRESET_TURN_RIGHT 0x04U

/* Internal dispatcher values. They are never serialized as MOTION_COMMAND. */
#define ROBOT_CONTROL_INTERNAL_PRESET_FORWARD    0x81U
#define ROBOT_CONTROL_INTERNAL_PRESET_BACKWARD   0x82U
#define ROBOT_CONTROL_INTERNAL_PRESET_TURN_LEFT  0x83U
#define ROBOT_CONTROL_INTERNAL_PRESET_TURN_RIGHT 0x84U

#define ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH       0x01U
#define ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_LEFT  0x02U
#define ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_RIGHT 0x03U
#define ROBOT_CONTROL_ACTUATOR_VACUUM           0x04U

#define ROBOT_CONTROL_ACTUATOR_OFF 0x00U
#define ROBOT_CONTROL_ACTUATOR_ON  0x01U
#define ROBOT_CONTROL_ACTUATOR_UNKNOWN 0xFFU

#define ROBOT_CONTROL_PERIPHERAL_RESULT_NONE               0x00U
#define ROBOT_CONTROL_PERIPHERAL_RESULT_ACCEPTED           0x01U
#define ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_BAD_STATE 0x02U
#define ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_RANGE     0x03U
#define ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_EXPIRED   0x04U
#define ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_INTERLOCK 0x05U
#define ROBOT_CONTROL_PERIPHERAL_RESULT_FAILED             0x06U

#define ROBOT_CONTROL_COMMAND_RESULT_NONE                 0x00U
#define ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED             0x01U
#define ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE   0x02U
#define ROBOT_CONTROL_COMMAND_RESULT_REJECTED_RANGE       0x03U
#define ROBOT_CONTROL_COMMAND_RESULT_REJECTED_EXPIRED     0x04U
#define ROBOT_CONTROL_COMMAND_RESULT_REJECTED_INTERLOCK   0x05U

#define ROBOT_CONTROL_STATE_SAFE_STANDBY 0x00U
#define ROBOT_CONTROL_STATE_READY        0x01U
#define ROBOT_CONTROL_STATE_MOVING       0x02U
#define ROBOT_CONTROL_STATE_STOPPING     0x03U
#define ROBOT_CONTROL_STATE_STOPPED      0x04U
#define ROBOT_CONTROL_STATE_FAULT        0x05U

typedef struct
{
    uint32_t message_id;
    uint32_t command_id;
    uint8_t command_code;
    uint8_t command_flags; /* Bit meanings are reserved for a later contract revision. */
    uint16_t valid_for_ms;
    int32_t linear_velocity_mm_s;
    int32_t angular_velocity_mrad_s;
} RobotControlMotionCommand;

typedef struct
{
    uint32_t message_id;
    uint32_t in_reply_to_message_id;
    uint32_t command_id;
    uint8_t command_result;
    uint8_t motion_state;
    uint16_t status_flags; /* Bit meanings are reserved for a later contract revision. */
    uint32_t active_command_id;
    uint32_t fault_flags;
} RobotControlMotionStatus;

typedef struct
{
    uint32_t message_id;
    uint32_t heartbeat_counter;
    uint8_t android_state;
    uint8_t flags; /* Bit meanings are reserved for a later contract revision. */
    uint16_t reserved;
} RobotControlHeartbeat;

typedef struct
{
    uint32_t message_id;
    uint32_t command_id;
    uint8_t preset_id;
    uint8_t reserved;
    uint16_t valid_for_ms;
} RobotControlDrivePreset;

typedef struct
{
    uint32_t message_id;
    uint32_t command_id;
    uint8_t actuator_id;
    uint8_t requested_state;
    uint16_t valid_for_ms;
} RobotControlPeripheralCommand;

typedef struct
{
    uint32_t message_id;
    uint32_t in_reply_to_message_id;
    uint32_t command_id;
    uint8_t actuator_id;
    uint8_t requested_state;
    uint8_t output_state;
    uint8_t result;
    uint32_t fault_flags;
} RobotControlPeripheralStatus;

RobotMotionStatus RobotControlLinkV1_EncodeMotionCommand(
    const RobotControlMotionCommand *command,
    uint8_t *out_data, size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotControlLinkV1_DecodeMotionCommand(
    const uint8_t *data, size_t length, RobotControlMotionCommand *out_command);

RobotMotionStatus RobotControlLinkV1_EncodeMotionStatus(
    const RobotControlMotionStatus *status,
    uint8_t *out_data, size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotControlLinkV1_DecodeMotionStatus(
    const uint8_t *data, size_t length, RobotControlMotionStatus *out_status);

RobotMotionStatus RobotControlLinkV1_EncodeHeartbeat(
    const RobotControlHeartbeat *heartbeat,
    uint8_t *out_data, size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotControlLinkV1_DecodeHeartbeat(
    const uint8_t *data, size_t length, RobotControlHeartbeat *out_heartbeat);

RobotMotionStatus RobotControlLinkV1_EncodeDrivePreset(
    const RobotControlDrivePreset *preset,
    uint8_t *out_data, size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotControlLinkV1_DecodeDrivePreset(
    const uint8_t *data, size_t length, RobotControlDrivePreset *out_preset);

RobotMotionStatus RobotControlLinkV1_EncodePeripheralCommand(
    const RobotControlPeripheralCommand *command,
    uint8_t *out_data, size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotControlLinkV1_DecodePeripheralCommand(
    const uint8_t *data, size_t length,
    RobotControlPeripheralCommand *out_command);
RobotMotionStatus RobotControlLinkV1_EncodePeripheralStatus(
    const RobotControlPeripheralStatus *status,
    uint8_t *out_data, size_t out_capacity, size_t *out_length);
RobotMotionStatus RobotControlLinkV1_DecodePeripheralStatus(
    const uint8_t *data, size_t length,
    RobotControlPeripheralStatus *out_status);

#ifdef __cplusplus
}
#endif

#endif
