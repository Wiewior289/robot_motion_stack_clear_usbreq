#include "robot_motion_payload_v1.h"

#include <float.h>
#include <string.h>

#if (FLT_RADIX != 2) || (FLT_MANT_DIG != 24) || (FLT_MAX_EXP != 128)
#error "ROBOT MOTION V1 requires IEEE-754 binary32 float"
#endif
typedef char robot_motion_float_must_be_4_bytes[(sizeof(float) == 4U) ? 1 : -1];

#define RECORD_FLAG_MASK 0x03U
#define RESULT_FLAG_MASK 0x0003U

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read_u64_le(const uint8_t *p)
{
    return (uint64_t)read_u32_le(p) | ((uint64_t)read_u32_le(p + 4U) << 32);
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

static void write_u64_le(uint8_t *p, uint64_t value)
{
    write_u32_le(p, (uint32_t)value);
    write_u32_le(p + 4U, (uint32_t)(value >> 32));
}

static uint8_t bits_are_nonfinite(uint32_t bits)
{
    return ((bits & 0x7F800000UL) == 0x7F800000UL) ? 1U : 0U;
}

static uint8_t known_sensor_value_count_valid(uint16_t sensor_id, uint8_t count)
{
    switch (sensor_id)
    {
        case ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED:
        case ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED:
        case ROBOT_MOTION_SENSOR_MAGNETIC_FIELD_UNCALIBRATED:
            return (count == 6U) ? 1U : 0U;
        case ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR:
        case ROBOT_MOTION_SENSOR_ROTATION_VECTOR:
            return ((count >= 3U) && (count <= 5U)) ? 1U : 0U;
        case ROBOT_MOTION_SENSOR_ACCELEROMETER:
        case ROBOT_MOTION_SENSOR_GYROSCOPE:
        case ROBOT_MOTION_SENSOR_MAGNETIC_FIELD:
        case ROBOT_MOTION_SENSOR_GRAVITY:
        case ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION:
            return (count == 3U) ? 1U : 0U;
        case ROBOT_MOTION_SENSOR_PRESSURE:
            return (count == 1U) ? 1U : 0U;
        default:
            return 1U;
    }
}

static uint8_t sensor_is_known(uint16_t sensor_id)
{
    return ((sensor_id >= ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED) &&
            (sensor_id <= ROBOT_MOTION_SENSOR_PRESSURE)) ? 1U : 0U;
}

static uint8_t sensor_is_uncalibrated(uint16_t sensor_id)
{
    return ((sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED) ||
            (sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED) ||
            (sensor_id == ROBOT_MOTION_SENSOR_MAGNETIC_FIELD_UNCALIBRATED)) ? 1U : 0U;
}

static RobotMotionStatus validate_common_header(const uint8_t *data,
                                                size_t length,
                                                uint8_t expected_type,
                                                uint16_t expected_body_len,
                                                uint32_t *message_id)
{
    uint16_t body_len;

    if ((data == NULL) || (length < ROBOT_MOTION_HEADER_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if (data[0] != ROBOT_MOTION_SCHEMA_VERSION)
        return ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION;
    if (data[2] != 0U || data[3] != 0U || data[6] != 0U || data[7] != 0U)
        return ROBOT_MOTION_STATUS_BAD_HEADER;
    if (data[1] != expected_type)
        return ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE;

    body_len = read_u16_le(data + 4U);
    if ((length > ROBOT_MOTION_MAX_MESSAGE_SIZE) ||
        ((size_t)body_len != (length - ROBOT_MOTION_HEADER_SIZE)) ||
        ((size_t)body_len + ROBOT_MOTION_HEADER_SIZE > ROBOT_MOTION_MAX_MESSAGE_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if ((expected_body_len != 0xFFFFU) && (body_len != expected_body_len))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    if (message_id != NULL)
        *message_id = read_u32_le(data + 8U);
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotMotion_DecodeImuBatch(const uint8_t *data,
                                             size_t length,
                                             RobotMotionImuBatch *out_batch)
{
    RobotMotionStatus status;
    size_t body_end;
    size_t offset;
    uint16_t count;
    uint16_t i;
    uint64_t previous_timestamp = 0U;

    if ((data == NULL) || (out_batch == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;

    (void)memset(out_batch, 0, sizeof(*out_batch));
    status = validate_common_header(data, length, ROBOT_MOTION_TYPE_IMU_BATCH,
                                    0xFFFFU, &out_batch->message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    if (length < (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_IMU_BATCH_HEADER_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    body_end = length;
    out_batch->stream_id = read_u32_le(data + 12U);
    out_batch->first_event_timestamp_ns = read_u64_le(data + 16U);
    out_batch->last_event_timestamp_ns = read_u64_le(data + 24U);
    count = read_u16_le(data + 32U);
    if (read_u16_le(data + 34U) != 0U)
        return ROBOT_MOTION_STATUS_BAD_RECORD;
    out_batch->ring_overwrite_total = read_u32_le(data + 36U);
    out_batch->tx_queue_drop_total = read_u32_le(data + 40U);

    if ((count == 0U) || (count > ROBOT_MOTION_MAX_RECORDS))
        return ROBOT_MOTION_STATUS_BAD_RECORD;

    offset = ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_IMU_BATCH_HEADER_SIZE;
    for (i = 0U; i < count; i++)
    {
        RobotMotionImuRecord *record = &out_batch->records[i];
        uint16_t record_len;
        uint16_t expected_len;
        uint8_t j;

        if ((offset > body_end) ||
            ((body_end - offset) < ROBOT_MOTION_RECORD_HEADER_SIZE))
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        record_len = read_u16_le(data + offset);
        if (record_len < ROBOT_MOTION_RECORD_HEADER_SIZE ||
            (size_t)record_len > (body_end - offset))
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        record->sensor_id = read_u16_le(data + offset + 2U);
        record->sample_sequence = read_u32_le(data + offset + 4U);
        record->event_timestamp_ns = read_u64_le(data + offset + 8U);
        record->accuracy = data[offset + 16U];
        record->value_format = data[offset + 17U];
        record->value_count = data[offset + 18U];
        record->sample_flags = data[offset + 19U];

        if ((record->accuracy > 3U) && (record->accuracy != 0xFFU))
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if (record->value_format != ROBOT_MOTION_VALUE_FORMAT_F32_LE)
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if ((record->value_count == 0U) ||
            (record->value_count > ROBOT_MOTION_MAX_VALUES))
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if ((record->sample_flags & (uint8_t)~RECORD_FLAG_MASK) != 0U)
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        expected_len = (uint16_t)(ROBOT_MOTION_RECORD_HEADER_SIZE +
                                  (4U * record->value_count));
        if (record_len != expected_len)
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if (known_sensor_value_count_valid(record->sensor_id,
                                           record->value_count) == 0U)
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if (sensor_is_known(record->sensor_id) != 0U)
        {
            if (sensor_is_uncalibrated(record->sensor_id) !=
                ((record->sample_flags & ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT) ? 1U : 0U))
                return ROBOT_MOTION_STATUS_BAD_RECORD;
        }
        if ((i > 0U) && (record->event_timestamp_ns < previous_timestamp))
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        record->has_nonfinite_value = 0U;
        for (j = 0U; j < record->value_count; j++)
        {
            uint32_t bits = read_u32_le(data + offset + ROBOT_MOTION_RECORD_HEADER_SIZE +
                                        (4U * j));
            (void)memcpy(&record->values[j], &bits, sizeof(bits));
            if (bits_are_nonfinite(bits) != 0U)
                record->has_nonfinite_value = 1U;
        }
        if (record->has_nonfinite_value !=
            ((record->sample_flags & ROBOT_MOTION_SAMPLE_FLAG_NONFINITE) ? 1U : 0U))
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        previous_timestamp = record->event_timestamp_ns;
        offset += record_len;
    }

    if (offset != body_end)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if ((out_batch->records[0].event_timestamp_ns != out_batch->first_event_timestamp_ns) ||
        (out_batch->records[count - 1U].event_timestamp_ns != out_batch->last_event_timestamp_ns))
        return ROBOT_MOTION_STATUS_BAD_RECORD;

    out_batch->record_count = count;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotMotion_EncodeImuBatch(const RobotMotionImuBatch *batch,
                                             uint8_t *out_data,
                                             size_t out_capacity,
                                             size_t *out_length)
{
    size_t body_len = ROBOT_MOTION_IMU_BATCH_HEADER_SIZE;
    size_t total_len;
    size_t offset;
    uint16_t i;
    uint64_t previous_timestamp = 0U;

    if ((batch == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if ((batch->record_count == 0U) ||
        (batch->record_count > ROBOT_MOTION_MAX_RECORDS))
        return ROBOT_MOTION_STATUS_BAD_RECORD;

    for (i = 0U; i < batch->record_count; i++)
    {
        const RobotMotionImuRecord *record = &batch->records[i];
        uint8_t j;
        uint8_t nonfinite = 0U;
        size_t record_len;

        if ((record->accuracy > 3U) && (record->accuracy != 0xFFU))
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if (record->value_format != ROBOT_MOTION_VALUE_FORMAT_F32_LE)
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if ((record->value_count == 0U) ||
            (record->value_count > ROBOT_MOTION_MAX_VALUES))
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if ((record->sample_flags & (uint8_t)~RECORD_FLAG_MASK) != 0U)
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if (known_sensor_value_count_valid(record->sensor_id,
                                           record->value_count) == 0U)
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if ((sensor_is_known(record->sensor_id) != 0U) &&
            (sensor_is_uncalibrated(record->sensor_id) !=
             ((record->sample_flags & ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT) ? 1U : 0U)))
            return ROBOT_MOTION_STATUS_BAD_RECORD;
        if ((i > 0U) && (record->event_timestamp_ns < previous_timestamp))
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        for (j = 0U; j < record->value_count; j++)
        {
            uint32_t bits;
            (void)memcpy(&bits, &record->values[j], sizeof(bits));
            if (bits_are_nonfinite(bits) != 0U)
                nonfinite = 1U;
        }
        if (nonfinite !=
            ((record->sample_flags & ROBOT_MOTION_SAMPLE_FLAG_NONFINITE) ? 1U : 0U))
            return ROBOT_MOTION_STATUS_BAD_RECORD;

        record_len = ROBOT_MOTION_RECORD_HEADER_SIZE + (4U * record->value_count);
        body_len += record_len;
        if ((body_len + ROBOT_MOTION_HEADER_SIZE) > ROBOT_MOTION_MAX_MESSAGE_SIZE)
            return ROBOT_MOTION_STATUS_BAD_LENGTH;
        previous_timestamp = record->event_timestamp_ns;
    }

    if ((batch->records[0].event_timestamp_ns != batch->first_event_timestamp_ns) ||
        (batch->records[batch->record_count - 1U].event_timestamp_ns !=
         batch->last_event_timestamp_ns))
        return ROBOT_MOTION_STATUS_BAD_RECORD;

    total_len = ROBOT_MOTION_HEADER_SIZE + body_len;
    if (out_capacity < total_len)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, total_len);
    out_data[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out_data[1] = ROBOT_MOTION_TYPE_IMU_BATCH;
    write_u16_le(out_data + 4U, (uint16_t)body_len);
    write_u32_le(out_data + 8U, batch->message_id);

    write_u32_le(out_data + 12U, batch->stream_id);
    write_u64_le(out_data + 16U, batch->first_event_timestamp_ns);
    write_u64_le(out_data + 24U, batch->last_event_timestamp_ns);
    write_u16_le(out_data + 32U, batch->record_count);
    /* Batch reserved field at offset 34 remains zero. */
    write_u32_le(out_data + 36U, batch->ring_overwrite_total);
    write_u32_le(out_data + 40U, batch->tx_queue_drop_total);

    offset = ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_IMU_BATCH_HEADER_SIZE;
    for (i = 0U; i < batch->record_count; i++)
    {
        const RobotMotionImuRecord *record = &batch->records[i];
        uint8_t j;
        uint16_t record_len = (uint16_t)(ROBOT_MOTION_RECORD_HEADER_SIZE +
                                         (4U * record->value_count));

        write_u16_le(out_data + offset, record_len);
        write_u16_le(out_data + offset + 2U, record->sensor_id);
        write_u32_le(out_data + offset + 4U, record->sample_sequence);
        write_u64_le(out_data + offset + 8U, record->event_timestamp_ns);
        out_data[offset + 16U] = record->accuracy;
        out_data[offset + 17U] = record->value_format;
        out_data[offset + 18U] = record->value_count;
        out_data[offset + 19U] = record->sample_flags;
        for (j = 0U; j < record->value_count; j++)
        {
            uint32_t bits;
            (void)memcpy(&bits, &record->values[j], sizeof(bits));
            write_u32_le(out_data + offset + ROBOT_MOTION_RECORD_HEADER_SIZE +
                         (4U * j), bits);
        }
        offset += record_len;
    }

    *out_length = total_len;
    return ROBOT_MOTION_STATUS_OK;
}

static RobotMotionStatus validate_motion_result(const RobotMotionResult *r)
{
    if (r == NULL)
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    if (r->detector_id != ROBOT_MOTION_DETECTOR_BENCH_THRESHOLD_V1)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (r->event_type > ROBOT_MOTION_EVENT_LIFT_Z)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if ((r->result_flags & (uint16_t)~RESULT_FLAG_MASK) != 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (r->led_action > ROBOT_MOTION_LED_DOUBLE_PULSE)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if ((uint32_t)r->records_used + (uint32_t)r->records_rejected !=
        (uint32_t)r->records_received)
        return ROBOT_MOTION_STATUS_BAD_RESULT;

    if (r->event_type == ROBOT_MOTION_EVENT_NONE)
    {
        if ((r->event_id != 0U) || (r->trigger_sensor_id != 0U) ||
            (r->trigger_sample_sequence != 0U) ||
            (r->trigger_event_timestamp_ns != 0U) ||
            (r->led_action != ROBOT_MOTION_LED_NONE) ||
            ((r->result_flags & ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED) != 0U))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    else if ((r->event_id == 0U) || (r->trigger_sensor_id == 0U) ||
             (r->trigger_event_timestamp_ns == 0U))
    {
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    }

    if ((r->result_flags & ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED) != 0U)
    {
        if (((r->event_type == ROBOT_MOTION_EVENT_IMPACT) &&
             (r->led_action != ROBOT_MOTION_LED_SINGLE_PULSE)) ||
            ((r->event_type == ROBOT_MOTION_EVENT_LIFT_Z) &&
             (r->led_action != ROBOT_MOTION_LED_DOUBLE_PULSE)) ||
            (r->event_type == ROBOT_MOTION_EVENT_NONE))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    else if (r->led_action != ROBOT_MOTION_LED_NONE)
    {
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotMotion_DecodeMotionResult(const uint8_t *data,
                                                 size_t length,
                                                 uint32_t *out_message_id,
                                                 RobotMotionResult *out_result)
{
    RobotMotionStatus status;
    const uint8_t *b;

    if ((data == NULL) || (out_result == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out_result, 0, sizeof(*out_result));
    status = validate_common_header(data, length, ROBOT_MOTION_TYPE_MOTION_RESULT,
                                    ROBOT_MOTION_MOTION_RESULT_BODY_SIZE,
                                    out_message_id);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;

    b = data + ROBOT_MOTION_HEADER_SIZE;
    out_result->in_reply_to_message_id = read_u32_le(b);
    out_result->event_id = read_u32_le(b + 4U);
    out_result->detector_id = read_u16_le(b + 8U);
    out_result->event_type = read_u16_le(b + 10U);
    out_result->trigger_sensor_id = read_u16_le(b + 12U);
    out_result->result_flags = read_u16_le(b + 14U);
    out_result->trigger_sample_sequence = read_u32_le(b + 16U);
    out_result->trigger_event_timestamp_ns = read_u64_le(b + 20U);
    out_result->analysis_duration_us = read_u32_le(b + 28U);
    out_result->records_received = read_u16_le(b + 32U);
    out_result->records_used = read_u16_le(b + 34U);
    out_result->records_rejected = read_u16_le(b + 36U);
    out_result->led_action = b[38U];
    if (b[39U] != 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    return validate_motion_result(out_result);
}

RobotMotionStatus RobotMotion_EncodeMotionResult(uint32_t message_id,
                                                 const RobotMotionResult *result,
                                                 uint8_t *out_data,
                                                 size_t out_capacity,
                                                 size_t *out_length)
{
    RobotMotionStatus status;
    uint8_t *b;

    if ((result == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    status = validate_motion_result(result);
    if (status != ROBOT_MOTION_STATUS_OK)
        return status;
    if (out_capacity < (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_MOTION_RESULT_BODY_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_HEADER_SIZE +
                 ROBOT_MOTION_MOTION_RESULT_BODY_SIZE);
    out_data[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out_data[1] = ROBOT_MOTION_TYPE_MOTION_RESULT;
    write_u16_le(out_data + 4U, ROBOT_MOTION_MOTION_RESULT_BODY_SIZE);
    write_u32_le(out_data + 8U, message_id);

    b = out_data + ROBOT_MOTION_HEADER_SIZE;
    write_u32_le(b, result->in_reply_to_message_id);
    write_u32_le(b + 4U, result->event_id);
    write_u16_le(b + 8U, result->detector_id);
    write_u16_le(b + 10U, result->event_type);
    write_u16_le(b + 12U, result->trigger_sensor_id);
    write_u16_le(b + 14U, result->result_flags);
    write_u32_le(b + 16U, result->trigger_sample_sequence);
    write_u64_le(b + 20U, result->trigger_event_timestamp_ns);
    write_u32_le(b + 28U, result->analysis_duration_us);
    write_u16_le(b + 32U, result->records_received);
    write_u16_le(b + 34U, result->records_used);
    write_u16_le(b + 36U, result->records_rejected);
    b[38U] = result->led_action;
    b[39U] = 0U;

    *out_length = ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_MOTION_RESULT_BODY_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}
