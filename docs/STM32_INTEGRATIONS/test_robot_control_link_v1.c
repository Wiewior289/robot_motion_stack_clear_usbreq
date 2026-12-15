#include "robot_control_link_v1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_motion_command_set_golden(void)
{
    static const uint8_t golden[] = {
        0x01,0x11,0x00,0x00,0x10,0x00,0x00,0x00,0x44,0x33,0x22,0x11,
        0x88,0x77,0x66,0x55,0x01,0xA5,0xE8,0x03,0xFA,0x00,0x00,0x00,
        0x0C,0xFE,0xFF,0xFF
    };
    RobotControlMotionCommand command;
    RobotControlMotionCommand decoded;
    uint8_t out[sizeof(golden)];
    size_t out_length = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.message_id = 0x11223344U;
    command.command_id = 0x55667788U;
    command.command_code = ROBOT_CONTROL_COMMAND_SET_MOTION;
    command.command_flags = 0xA5U;
    command.valid_for_ms = 1000U;
    command.linear_velocity_mm_s = 250;
    command.angular_velocity_mrad_s = -500;

    assert(RobotControlLinkV1_EncodeMotionCommand(
               &command, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(golden));
    assert(memcmp(out, golden, sizeof(golden)) == 0);
    assert(RobotControlLinkV1_DecodeMotionCommand(
               golden, sizeof(golden), &decoded) == ROBOT_MOTION_STATUS_OK);
    assert(decoded.message_id == command.message_id);
    assert(decoded.command_id == command.command_id);
    assert(decoded.command_flags == 0xA5U);
    assert(decoded.valid_for_ms == 1000U);
    assert(decoded.linear_velocity_mm_s == 250);
    assert(decoded.angular_velocity_mrad_s == -500);
}

static void test_motion_command_stop_golden(void)
{
    static const uint8_t golden[] = {
        0x01,0x11,0x00,0x00,0x10,0x00,0x00,0x00,0x22,0x00,0x00,0x00,
        0x04,0x03,0x02,0x01,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00
    };
    RobotControlMotionCommand command;
    RobotControlMotionCommand decoded;
    uint8_t out[sizeof(golden)];
    size_t out_length = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.message_id = 0x22U;
    command.command_id = 0x01020304U;
    command.command_code = ROBOT_CONTROL_COMMAND_STOP;
    assert(RobotControlLinkV1_EncodeMotionCommand(
               &command, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(memcmp(out, golden, sizeof(golden)) == 0);
    assert(RobotControlLinkV1_DecodeMotionCommand(
               golden, sizeof(golden), &decoded) == ROBOT_MOTION_STATUS_OK);
    assert(decoded.command_code == ROBOT_CONTROL_COMMAND_STOP);
    assert(decoded.valid_for_ms == 0U);
}

static void test_motion_status_golden(void)
{
    static const uint8_t golden[] = {
        0x01,0x03,0x00,0x00,0x14,0x00,0x00,0x00,0xDD,0xCC,0xBB,0xAA,
        0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,0x01,0x02,0x03,0x00,
        0x88,0x77,0x66,0x55,0x10,0x00,0x00,0x00
    };
    RobotControlMotionStatus status;
    RobotControlMotionStatus decoded;
    uint8_t out[sizeof(golden)];
    size_t out_length = 0U;

    (void)memset(&status, 0, sizeof(status));
    status.message_id = 0xAABBCCDDU;
    status.in_reply_to_message_id = 0x11223344U;
    status.command_id = 0x55667788U;
    status.command_result = ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED;
    status.motion_state = ROBOT_CONTROL_STATE_MOVING;
    status.status_flags = 3U;
    status.active_command_id = 0x55667788U;
    status.fault_flags = 0x10U;

    assert(RobotControlLinkV1_EncodeMotionStatus(
               &status, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(golden));
    assert(memcmp(out, golden, sizeof(golden)) == 0);
    assert(RobotControlLinkV1_DecodeMotionStatus(
               golden, sizeof(golden), &decoded) == ROBOT_MOTION_STATUS_OK);
    assert(decoded.message_id == status.message_id);
    assert(decoded.command_id == status.command_id);
    assert(decoded.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(decoded.motion_state == ROBOT_CONTROL_STATE_MOVING);
    assert(decoded.fault_flags == 0x10U);
}

static void test_heartbeat_golden(void)
{
    static const uint8_t golden[] = {
        0x01,0x10,0x00,0x00,0x08,0x00,0x00,0x00,0x04,0x03,0x02,0x01,
        0x44,0x33,0x22,0x11,0x02,0xA5,0x00,0x00
    };
    RobotControlHeartbeat heartbeat;
    RobotControlHeartbeat decoded;
    uint8_t out[sizeof(golden)];
    size_t out_length = 0U;

    (void)memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = 0x01020304U;
    heartbeat.heartbeat_counter = 0x11223344U;
    heartbeat.android_state = 2U;
    heartbeat.flags = 0xA5U;

    assert(RobotControlLinkV1_EncodeHeartbeat(
               &heartbeat, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(golden));
    assert(memcmp(out, golden, sizeof(golden)) == 0);
    assert(RobotControlLinkV1_DecodeHeartbeat(
               golden, sizeof(golden), &decoded) == ROBOT_MOTION_STATUS_OK);
    assert(decoded.message_id == heartbeat.message_id);
    assert(decoded.heartbeat_counter == heartbeat.heartbeat_counter);
    assert(decoded.android_state == 2U && decoded.flags == 0xA5U);
}

static void test_drive_preset_golden(void)
{
    static const uint8_t golden[] = {
        0x01,0x14,0x00,0x00,0x08,0x00,0x00,0x00,0x44,0x33,0x22,0x11,
        0x88,0x77,0x66,0x55,0x01,0x00,0xF4,0x01
    };
    RobotControlDrivePreset preset;
    RobotControlDrivePreset decoded;
    uint8_t out[sizeof(golden)];
    size_t out_length = 0U;

    (void)memset(&preset, 0, sizeof(preset));
    preset.message_id = 0x11223344U;
    preset.command_id = 0x55667788U;
    preset.preset_id = ROBOT_CONTROL_DRIVE_PRESET_FORWARD;
    preset.valid_for_ms = 500U;

    assert(RobotControlLinkV1_EncodeDrivePreset(
        &preset, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(golden));
    assert(memcmp(out, golden, sizeof(golden)) == 0);
    assert(RobotControlLinkV1_DecodeDrivePreset(
        golden, sizeof(golden), &decoded) == ROBOT_MOTION_STATUS_OK);
    assert(decoded.message_id == preset.message_id);
    assert(decoded.command_id == preset.command_id);
    assert(decoded.preset_id == ROBOT_CONTROL_DRIVE_PRESET_FORWARD);
    assert(decoded.valid_for_ms == 500U);
}

static void test_peripheral_command_and_status_golden(void)
{
    static const uint8_t command_golden[] = {
        0x01,0x12,0x00,0x00,0x08,0x00,0x00,0x00,
        0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,
        0x04,0x01,0xE8,0x03
    };
    static const uint8_t status_golden[] = {
        0x01,0x13,0x00,0x00,0x10,0x00,0x00,0x00,
        0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,
        0x88,0x77,0x66,0x55,0x04,0x01,0xFF,0x02,0,0,0,0
    };
    RobotControlPeripheralCommand command;
    RobotControlPeripheralCommand decoded_command;
    RobotControlPeripheralStatus status;
    RobotControlPeripheralStatus decoded_status;
    uint8_t out[sizeof(status_golden)];
    size_t out_length = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.message_id = 0x11223344U;
    command.command_id = 0x55667788U;
    command.actuator_id = ROBOT_CONTROL_ACTUATOR_VACUUM;
    command.requested_state = ROBOT_CONTROL_ACTUATOR_ON;
    command.valid_for_ms = 1000U;
    assert(RobotControlLinkV1_EncodePeripheralCommand(
        &command, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(command_golden));
    assert(memcmp(out, command_golden, sizeof(command_golden)) == 0);
    assert(RobotControlLinkV1_DecodePeripheralCommand(
        command_golden, sizeof(command_golden), &decoded_command) ==
        ROBOT_MOTION_STATUS_OK);
    assert(decoded_command.actuator_id == ROBOT_CONTROL_ACTUATOR_VACUUM);
    assert(decoded_command.valid_for_ms == 1000U);

    (void)memset(&status, 0, sizeof(status));
    status.message_id = 0x55667788U;
    status.in_reply_to_message_id = 0x11223344U;
    status.command_id = 0x55667788U;
    status.actuator_id = ROBOT_CONTROL_ACTUATOR_VACUUM;
    status.requested_state = ROBOT_CONTROL_ACTUATOR_ON;
    status.output_state = ROBOT_CONTROL_ACTUATOR_UNKNOWN;
    status.result = ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_BAD_STATE;
    assert(RobotControlLinkV1_EncodePeripheralStatus(
        &status, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(status_golden));
    assert(memcmp(out, status_golden, sizeof(status_golden)) == 0);
    assert(RobotControlLinkV1_DecodePeripheralStatus(
        status_golden, sizeof(status_golden), &decoded_status) ==
        ROBOT_MOTION_STATUS_OK);
    assert(decoded_status.output_state == ROBOT_CONTROL_ACTUATOR_UNKNOWN);
    assert(decoded_status.result == ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_BAD_STATE);

    command.valid_for_ms = 0U;
    assert(RobotControlLinkV1_EncodePeripheralCommand(
        &command, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_BAD_RESULT);
}

static void test_shared_side_brush_pair_id(void)
{
    static const uint8_t golden[] = {
        0x01,0x12,0x00,0x00,0x08,0x00,0x00,0x00,
        0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,
        0x02,0x01,0xE8,0x03
    };
    RobotControlPeripheralCommand command;
    RobotControlPeripheralCommand decoded;
    uint8_t out[sizeof(golden)];
    size_t out_length = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.message_id = 0x11223344U;
    command.command_id = 0x55667788U;
    command.actuator_id = ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_PAIR;
    command.requested_state = ROBOT_CONTROL_ACTUATOR_ON;
    command.valid_for_ms = 1000U;
    assert(RobotControlLinkV1_EncodePeripheralCommand(
        &command, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_OK);
    assert(out_length == sizeof(golden));
    assert(memcmp(out, golden, sizeof(golden)) == 0);
    assert(RobotControlLinkV1_DecodePeripheralCommand(
        golden, sizeof(golden), &decoded) == ROBOT_MOTION_STATUS_OK);
    assert(decoded.actuator_id == ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_PAIR);

    command.actuator_id = 0x04U;
    assert(RobotControlLinkV1_EncodePeripheralCommand(
        &command, out, sizeof(out), &out_length) == ROBOT_MOTION_STATUS_BAD_RESULT);
}

static void test_rejects_invalid_semantics_and_reserved_fields(void)
{
    RobotControlMotionCommand command;
    RobotControlMotionStatus status;
    RobotControlHeartbeat heartbeat;
    uint8_t bytes[ROBOT_MOTION_HEADER_SIZE + ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE];
    size_t out_length = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.command_code = ROBOT_CONTROL_COMMAND_STOP;
    command.linear_velocity_mm_s = 1;
    assert(RobotControlLinkV1_EncodeMotionCommand(
               &command, bytes, sizeof(bytes), &out_length) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);

    (void)memset(&status, 0, sizeof(status));
    status.command_id = 1U;
    status.command_result = ROBOT_CONTROL_COMMAND_RESULT_NONE;
    assert(RobotControlLinkV1_EncodeMotionStatus(
               &status, bytes, sizeof(bytes), &out_length) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);

    (void)memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.reserved = 1U;
    assert(RobotControlLinkV1_EncodeHeartbeat(
               &heartbeat, bytes, sizeof(bytes), &out_length) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);

    /* Valid heartbeat with a nonzero reserved body field must be rejected. */
    {
        static const uint8_t heartbeat_bytes[20] = {
            0x01,0x10,0x00,0x00,0x08,0x00,0x00,0x00,0,0,0,0,
            0,0,0,0,0,0,1,0
        };
        assert(RobotControlLinkV1_DecodeHeartbeat(
                   heartbeat_bytes, sizeof(heartbeat_bytes), &heartbeat) ==
               ROBOT_MOTION_STATUS_BAD_RECORD);
    }
}

int main(void)
{
    test_motion_command_set_golden();
    test_motion_command_stop_golden();
    test_motion_status_golden();
    test_heartbeat_golden();
    test_drive_preset_golden();
    test_peripheral_command_and_status_golden();
    test_shared_side_brush_pair_id();
    test_rejects_invalid_semantics_and_reserved_fields();
    puts("ROBOT CONTROL LINK V1 C codec tests passed");
    return 0;
}
