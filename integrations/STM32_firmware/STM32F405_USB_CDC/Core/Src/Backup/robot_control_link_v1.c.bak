#include "robot_control_link_v1.h"

#include <string.h>

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16_le(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void write_u32_le(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static RobotMotionStatus validate_header(const uint8_t *data,
                                         size_t length,
                                         uint8_t expected_type,
                                         uint16_t expected_body_size,
                                         uint32_t *message_id)
{
    uint16_t body_size;

    if (data == NULL)
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    if (length < ROBOT_MOTION_HEADER_SIZE)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if (data[0] != ROBOT_MOTION_SCHEMA_VERSION)
        return ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION;
    if ((data[2] != 0U) || (data[3] != 0U) ||
        (data[6] != 0U) || (data[7] != 0U))
        return ROBOT_MOTION_STATUS_BAD_HEADER;
    if (data[1] != expected_type)
        return ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE;

    body_size = read_u16_le(data + 4U);
    if ((body_size != expected_body_size) ||
        (length != (ROBOT_MOTION_HEADER_SIZE + (size_t)body_size)) ||
        (length > ROBOT_MOTION_MAX_MESSAGE_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    if (message_id != NULL)
        *message_id = read_u32_le(data + 8U);
    return ROBOT_MOTION_STATUS_OK;
}

static void write_header(uint8_t *out,
                         uint8_t message_type,
                         uint16_t body_size,
                         uint32_t message_id)
{
    out[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out[1] = message_type;
    out[2] = 0U;
    out[3] = 0U;
    write_u16_le(out + 4U, body_size);
    out[6] = 0U;
    out[7] = 0U;
    write_u32_le(out + 8U, message_id);
}

static uint8_t valid_motion_command(const RobotControlMotionCommand *c)
{
    if (c->command_code == ROBOT_CONTROL_COMMAND_SET_MOTION)
        return (c->valid_for_ms != 0U) ? 1U : 0U;
    if (c->command_code == ROBOT_CONTROL_COMMAND_STOP)
    {
        return ((c->valid_for_ms == 0U) &&
                (c->linear_velocity_mm_s == 0) &&
                (c->angular_velocity_mrad_s == 0)) ? 1U : 0U;
    }
    return 0U;
}

static uint8_t valid_motion_status(const RobotControlMotionStatus *s)
{
    if ((s->command_result > ROBOT_CONTROL_COMMAND_RESULT_REJECTED_INTERLOCK) ||
        (s->motion_state > ROBOT_CONTROL_STATE_FAULT))
        return 0U;
    if (s->command_result == ROBOT_CONTROL_COMMAND_RESULT_NONE)
        return (s->command_id == 0U) ? 1U : 0U;
    return (s->command_id != 0U) ? 1U : 0U;
}

RobotMotionStatus RobotControlLinkV1_EncodeMotionCommand(
    const RobotControlMotionCommand *c,
    uint8_t *out_data, size_t out_capacity, size_t *out_length)
{
    uint8_t *b;

    if ((c == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (valid_motion_command(c) == 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE +
                        ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                            ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE);
    write_header(out_data, ROBOT_CONTROL_TYPE_MOTION_COMMAND,
                 ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE, c->message_id);
    b = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(b, c->command_id);
    b[4] = c->command_code;
    b[5] = c->command_flags;
    write_u16_le(b + 6U, c->valid_for_ms);
    write_u32_le(b + 8U, (uint32_t)c->linear_velocity_mm_s);
    write_u32_le(b + 12U, (uint32_t)c->angular_velocity_mrad_s);
    *out_length = ROBOT_MOTION_HEADER_SIZE +
                  ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotControlLinkV1_DecodeMotionCommand(
    const uint8_t *data, size_t length, RobotControlMotionCommand *out)
{
    RobotMotionStatus status;
    const uint8_t *b;

    if ((data == NULL) || (out == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out, 0, sizeof(*out));
    status = validate_header(data, length,
                             ROBOT_CONTROL_TYPE_MOTION_COMMAND,
                             ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE,
                             &out->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    b = data + ROBOT_MOTION_HEADER_SIZE;
    out->command_id = read_u32_le(b);
    out->command_code = b[4];
    out->command_flags = b[5];
    out->valid_for_ms = read_u16_le(b + 6U);
    {
        uint32_t linear_bits = read_u32_le(b + 8U);
        uint32_t angular_bits = read_u32_le(b + 12U);
        (void)memcpy(&out->linear_velocity_mm_s, &linear_bits, sizeof(linear_bits));
        (void)memcpy(&out->angular_velocity_mrad_s, &angular_bits, sizeof(angular_bits));
    }
    return (valid_motion_command(out) != 0U) ?
           ROBOT_MOTION_STATUS_OK : ROBOT_MOTION_STATUS_BAD_RECORD;
}

RobotMotionStatus RobotControlLinkV1_EncodeMotionStatus(
    const RobotControlMotionStatus *s,
    uint8_t *out_data, size_t out_capacity, size_t *out_length)
{
    uint8_t *b;

    if ((s == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (valid_motion_status(s) == 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE +
                        ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                            ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE);
    write_header(out_data, ROBOT_CONTROL_TYPE_MOTION_STATUS,
                 ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE, s->message_id);
    b = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(b, s->in_reply_to_message_id);
    write_u32_le(b + 4U, s->command_id);
    b[8] = s->command_result;
    b[9] = s->motion_state;
    write_u16_le(b + 10U, s->status_flags);
    write_u32_le(b + 12U, s->active_command_id);
    write_u32_le(b + 16U, s->fault_flags);
    *out_length = ROBOT_MOTION_HEADER_SIZE +
                  ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotControlLinkV1_DecodeMotionStatus(
    const uint8_t *data, size_t length, RobotControlMotionStatus *out)
{
    RobotMotionStatus status;
    const uint8_t *b;

    if ((data == NULL) || (out == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out, 0, sizeof(*out));
    status = validate_header(data, length,
                             ROBOT_CONTROL_TYPE_MOTION_STATUS,
                             ROBOT_CONTROL_MOTION_STATUS_BODY_SIZE,
                             &out->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    b = data + ROBOT_MOTION_HEADER_SIZE;
    out->in_reply_to_message_id = read_u32_le(b);
    out->command_id = read_u32_le(b + 4U);
    out->command_result = b[8];
    out->motion_state = b[9];
    out->status_flags = read_u16_le(b + 10U);
    out->active_command_id = read_u32_le(b + 12U);
    out->fault_flags = read_u32_le(b + 16U);
    return (valid_motion_status(out) != 0U) ?
           ROBOT_MOTION_STATUS_OK : ROBOT_MOTION_STATUS_BAD_RECORD;
}

RobotMotionStatus RobotControlLinkV1_EncodeHeartbeat(
    const RobotControlHeartbeat *h,
    uint8_t *out_data, size_t out_capacity, size_t *out_length)
{
    uint8_t *b;

    if ((h == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (h->reserved != 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE +
                        ROBOT_CONTROL_HEARTBEAT_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                            ROBOT_CONTROL_HEARTBEAT_BODY_SIZE);
    write_header(out_data, ROBOT_CONTROL_TYPE_HEARTBEAT,
                 ROBOT_CONTROL_HEARTBEAT_BODY_SIZE, h->message_id);
    b = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(b, h->heartbeat_counter);
    b[4] = h->android_state;
    b[5] = h->flags;
    write_u16_le(b + 6U, 0U);
    *out_length = ROBOT_MOTION_HEADER_SIZE +
                  ROBOT_CONTROL_HEARTBEAT_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotControlLinkV1_DecodeHeartbeat(
    const uint8_t *data, size_t length, RobotControlHeartbeat *out)
{
    RobotMotionStatus status;
    const uint8_t *b;

    if ((data == NULL) || (out == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out, 0, sizeof(*out));
    status = validate_header(data, length,
                             ROBOT_CONTROL_TYPE_HEARTBEAT,
                             ROBOT_CONTROL_HEARTBEAT_BODY_SIZE,
                             &out->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    b = data + ROBOT_MOTION_HEADER_SIZE;
    out->heartbeat_counter = read_u32_le(b);
    out->android_state = b[4];
    out->flags = b[5];
    out->reserved = read_u16_le(b + 6U);
    return (out->reserved == 0U) ?
           ROBOT_MOTION_STATUS_OK : ROBOT_MOTION_STATUS_BAD_RECORD;
}


static uint8_t valid_drive_preset(const RobotControlDrivePreset *preset)
{
    return ((preset != NULL) &&
            (preset->command_id != 0U) &&
            (preset->preset_id >= ROBOT_CONTROL_DRIVE_PRESET_FORWARD) &&
            (preset->preset_id <= ROBOT_CONTROL_DRIVE_PRESET_TURN_RIGHT) &&
            (preset->reserved == 0U) &&
            (preset->valid_for_ms != 0U)) ? 1U : 0U;
}

RobotMotionStatus RobotControlLinkV1_EncodeDrivePreset(
    const RobotControlDrivePreset *preset,
    uint8_t *out_data, size_t out_capacity, size_t *out_length)
{
    uint8_t *body;

    if ((preset == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (valid_drive_preset(preset) == 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE +
                        ROBOT_CONTROL_DRIVE_PRESET_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                            ROBOT_CONTROL_DRIVE_PRESET_BODY_SIZE);
    write_header(out_data, ROBOT_CONTROL_TYPE_DRIVE_PRESET,
                 ROBOT_CONTROL_DRIVE_PRESET_BODY_SIZE, preset->message_id);
    body = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(body, preset->command_id);
    body[4] = preset->preset_id;
    body[5] = 0U;
    write_u16_le(body + 6U, preset->valid_for_ms);
    *out_length = ROBOT_MOTION_HEADER_SIZE +
                  ROBOT_CONTROL_DRIVE_PRESET_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotControlLinkV1_DecodeDrivePreset(
    const uint8_t *data, size_t length, RobotControlDrivePreset *out_preset)
{
    RobotMotionStatus status;
    const uint8_t *body;

    if ((data == NULL) || (out_preset == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out_preset, 0, sizeof(*out_preset));
    status = validate_header(data, length,
                             ROBOT_CONTROL_TYPE_DRIVE_PRESET,
                             ROBOT_CONTROL_DRIVE_PRESET_BODY_SIZE,
                             &out_preset->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    body = data + ROBOT_MOTION_HEADER_SIZE;
    out_preset->command_id = read_u32_le(body);
    out_preset->preset_id = body[4];
    out_preset->reserved = body[5];
    out_preset->valid_for_ms = read_u16_le(body + 6U);
    return (valid_drive_preset(out_preset) != 0U) ?
           ROBOT_MOTION_STATUS_OK : ROBOT_MOTION_STATUS_BAD_RECORD;
}


static uint8_t valid_actuator_id(uint8_t actuator_id)
{
    return ((actuator_id >= ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH) &&
            (actuator_id <= ROBOT_CONTROL_ACTUATOR_VACUUM)) ? 1U : 0U;
}

static uint8_t valid_peripheral_command(
    const RobotControlPeripheralCommand *command)
{
    if ((command == NULL) || (command->command_id == 0U) ||
        (valid_actuator_id(command->actuator_id) == 0U) ||
        (command->requested_state > ROBOT_CONTROL_ACTUATOR_ON))
        return 0U;

    if (command->requested_state == ROBOT_CONTROL_ACTUATOR_OFF)
        return (command->valid_for_ms == 0U) ? 1U : 0U;

    return (command->valid_for_ms != 0U) ? 1U : 0U;
}

static uint8_t valid_peripheral_status(
    const RobotControlPeripheralStatus *status)
{
    if ((status == NULL) || (status->command_id == 0U) ||
        (valid_actuator_id(status->actuator_id) == 0U) ||
        (status->requested_state > ROBOT_CONTROL_ACTUATOR_ON) ||
        ((status->output_state != ROBOT_CONTROL_ACTUATOR_OFF) &&
         (status->output_state != ROBOT_CONTROL_ACTUATOR_ON) &&
         (status->output_state != ROBOT_CONTROL_ACTUATOR_UNKNOWN)) ||
        (status->result < ROBOT_CONTROL_PERIPHERAL_RESULT_ACCEPTED) ||
        (status->result > ROBOT_CONTROL_PERIPHERAL_RESULT_FAILED))
        return 0U;
    return 1U;
}

RobotMotionStatus RobotControlLinkV1_EncodePeripheralCommand(
    const RobotControlPeripheralCommand *command,
    uint8_t *out_data, size_t out_capacity, size_t *out_length)
{
    uint8_t *body;

    if ((command == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (valid_peripheral_command(command) == 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE +
                        ROBOT_CONTROL_PERIPHERAL_COMMAND_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                            ROBOT_CONTROL_PERIPHERAL_COMMAND_BODY_SIZE);
    write_header(out_data, ROBOT_CONTROL_TYPE_PERIPHERAL_COMMAND,
                 ROBOT_CONTROL_PERIPHERAL_COMMAND_BODY_SIZE, command->message_id);
    body = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(body, command->command_id);
    body[4] = command->actuator_id;
    body[5] = command->requested_state;
    write_u16_le(body + 6U, command->valid_for_ms);
    *out_length = ROBOT_MOTION_HEADER_SIZE +
                  ROBOT_CONTROL_PERIPHERAL_COMMAND_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotControlLinkV1_DecodePeripheralCommand(
    const uint8_t *data, size_t length,
    RobotControlPeripheralCommand *out_command)
{
    RobotMotionStatus status;
    const uint8_t *body;

    if ((data == NULL) || (out_command == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out_command, 0, sizeof(*out_command));
    status = validate_header(data, length,
                             ROBOT_CONTROL_TYPE_PERIPHERAL_COMMAND,
                             ROBOT_CONTROL_PERIPHERAL_COMMAND_BODY_SIZE,
                             &out_command->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    body = data + ROBOT_MOTION_HEADER_SIZE;
    out_command->command_id = read_u32_le(body);
    out_command->actuator_id = body[4];
    out_command->requested_state = body[5];
    out_command->valid_for_ms = read_u16_le(body + 6U);
    return (valid_peripheral_command(out_command) != 0U) ?
           ROBOT_MOTION_STATUS_OK : ROBOT_MOTION_STATUS_BAD_RECORD;
}

RobotMotionStatus RobotControlLinkV1_EncodePeripheralStatus(
    const RobotControlPeripheralStatus *status,
    uint8_t *out_data, size_t out_capacity, size_t *out_length)
{
    uint8_t *body;

    if ((status == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (valid_peripheral_status(status) == 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE +
                        ROBOT_CONTROL_PERIPHERAL_STATUS_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                            ROBOT_CONTROL_PERIPHERAL_STATUS_BODY_SIZE);
    write_header(out_data, ROBOT_CONTROL_TYPE_PERIPHERAL_STATUS,
                 ROBOT_CONTROL_PERIPHERAL_STATUS_BODY_SIZE, status->message_id);
    body = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(body, status->in_reply_to_message_id);
    write_u32_le(body + 4U, status->command_id);
    body[8] = status->actuator_id;
    body[9] = status->requested_state;
    body[10] = status->output_state;
    body[11] = status->result;
    write_u32_le(body + 12U, status->fault_flags);
    *out_length = ROBOT_MOTION_HEADER_SIZE +
                  ROBOT_CONTROL_PERIPHERAL_STATUS_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotControlLinkV1_DecodePeripheralStatus(
    const uint8_t *data, size_t length,
    RobotControlPeripheralStatus *out_status)
{
    RobotMotionStatus status;
    const uint8_t *body;

    if ((data == NULL) || (out_status == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out_status, 0, sizeof(*out_status));
    status = validate_header(data, length,
                             ROBOT_CONTROL_TYPE_PERIPHERAL_STATUS,
                             ROBOT_CONTROL_PERIPHERAL_STATUS_BODY_SIZE,
                             &out_status->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    body = data + ROBOT_MOTION_HEADER_SIZE;
    out_status->in_reply_to_message_id = read_u32_le(body);
    out_status->command_id = read_u32_le(body + 4U);
    out_status->actuator_id = body[8];
    out_status->requested_state = body[9];
    out_status->output_state = body[10];
    out_status->result = body[11];
    out_status->fault_flags = read_u32_le(body + 12U);
    return (valid_peripheral_status(out_status) != 0U) ?
           ROBOT_MOTION_STATUS_OK : ROBOT_MOTION_STATUS_BAD_RECORD;
}
