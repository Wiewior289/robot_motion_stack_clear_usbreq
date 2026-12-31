#include "robot_motion_result_v2.h"

#include <string.h>

static void wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static void wr64(uint8_t *p, uint64_t v)
{
    wr32(p, (uint32_t)v);
    wr32(p + 4U, (uint32_t)(v >> 32));
}

static uint8_t finite_f32(float value)
{
    uint32_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    return ((bits & 0x7F800000UL) != 0x7F800000UL) ? 1U : 0U;
}

static void wr_f32(uint8_t *p, float value)
{
    uint32_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    wr32(p, bits);
}

static uint8_t axis_family(uint8_t axis_id)
{
    return (axis_id > ROBOT_MOTION_V2_AXIS_Z) ?
           (uint8_t)(axis_id - 3U) : axis_id;
}

static uint8_t expected_led(const RobotMotionResultV2 *r)
{
    uint8_t axis;
    if (r->event_type == ROBOT_MOTION_V2_EVENT_IMPACT)
        return ROBOT_MOTION_V2_LED_SINGLE;
    if ((r->event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION) ||
        (r->event_type == ROBOT_MOTION_V2_EVENT_TILT))
    {
        axis = axis_family(r->axis_id);
        if (axis == ROBOT_MOTION_V2_AXIS_X)
            return ROBOT_MOTION_V2_LED_SINGLE;
        if (axis == ROBOT_MOTION_V2_AXIS_Y)
            return ROBOT_MOTION_V2_LED_DOUBLE;
        if (axis == ROBOT_MOTION_V2_AXIS_Z)
            return ROBOT_MOTION_V2_LED_TRIPLE;
    }
    return ROBOT_MOTION_V2_LED_NONE;
}

static RobotMotionStatus validate(const RobotMotionResultV2 *r)
{
    uint8_t led;
    if (r == NULL) return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    if ((r->detector_id != ROBOT_MOTION_DETECTOR_ADAPTIVE_V2) || (r->config_id == 0U))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if (r->event_type > ROBOT_MOTION_V2_EVENT_TILT)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if ((r->result_flags & (uint16_t)~0x0003U) != 0U)
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    if ((uint32_t)r->records_used + (uint32_t)r->records_rejected !=
        (uint32_t)r->records_received)
        return ROBOT_MOTION_STATUS_BAD_RESULT;

    if (r->event_type == ROBOT_MOTION_V2_EVENT_NONE)
    {
        if ((r->event_id != 0U) || (r->trigger_sensor_id != 0U) ||
            (r->trigger_sample_sequence != 0U) ||
            (r->trigger_event_timestamp_ns != 0U) ||
            (r->axis_id != ROBOT_MOTION_V2_AXIS_NONE) ||
            (r->led_action != ROBOT_MOTION_V2_LED_NONE) ||
            ((r->result_flags & ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED) != 0U))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    else
    {
        if ((r->event_id == 0U) || (r->trigger_sensor_id == 0U) ||
            (r->trigger_event_timestamp_ns == 0U))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
        if ((r->event_type == ROBOT_MOTION_V2_EVENT_IMPACT) &&
            (r->axis_id > ROBOT_MOTION_V2_AXIS_MAX))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
        if ((r->event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION) &&
            ((r->axis_id < ROBOT_MOTION_V2_AXIS_X) ||
             (r->axis_id > ROBOT_MOTION_V2_AXIS_MAX)))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
        if ((r->event_type == ROBOT_MOTION_V2_EVENT_TILT) &&
            ((r->axis_id < ROBOT_MOTION_V2_AXIS_X) ||
             (r->axis_id > ROBOT_MOTION_V2_AXIS_Z)))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
    }

    led = expected_led(r);
    if ((r->result_flags & ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED) != 0U)
    {
        if ((led == ROBOT_MOTION_V2_LED_NONE) || (r->led_action != led))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    else if (r->led_action != ROBOT_MOTION_V2_LED_NONE)
    {
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotMotionV2_EncodeResult(uint32_t message_id,
                                             const RobotMotionResultV2 *r,
                                             uint8_t *out_data,
                                             size_t out_capacity,
                                             size_t *out_length)
{
    uint8_t *b;
    RobotMotionStatus status;

    if ((r == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    status = validate(r);
    if (status != ROBOT_MOTION_STATUS_OK) return status;
    if (out_capacity < ROBOT_MOTION_RESULT_V2_WIRE_SIZE)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    (void)memset(out_data, 0, ROBOT_MOTION_RESULT_V2_WIRE_SIZE);
    out_data[0] = ROBOT_MOTION_SCHEMA_VERSION;
    out_data[1] = ROBOT_MOTION_TYPE_MOTION_RESULT_V2;
    wr16(out_data + 4U, ROBOT_MOTION_RESULT_V2_BODY_SIZE);
    wr32(out_data + 8U, message_id);

    b = out_data + ROBOT_MOTION_HEADER_SIZE;
    wr32(b, r->in_reply_to_message_id);
    wr32(b + 4U, r->event_id);
    wr16(b + 8U, r->detector_id);
    wr16(b + 10U, r->event_type);
    wr16(b + 12U, r->trigger_sensor_id);
    wr16(b + 14U, r->result_flags);
    wr32(b + 16U, r->trigger_sample_sequence);
    wr64(b + 20U, r->trigger_event_timestamp_ns);
    wr32(b + 28U, r->analysis_duration_us);
    wr16(b + 32U, r->records_received);
    wr16(b + 34U, r->records_used);
    wr16(b + 36U, r->records_rejected);
    b[38U] = r->led_action;
    b[39U] = r->axis_id;
    wr32(b + 40U, r->config_id);
    *out_length = ROBOT_MOTION_RESULT_V2_WIRE_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}

RobotMotionStatus RobotMotionV2_EncodeDiagnosticResult(
                                             uint32_t message_id,
                                             const RobotMotionResultV2 *r,
                                             const RobotMotionDetectorV2Diagnostic *d,
                                             uint8_t *out_data,
                                             size_t out_capacity,
                                             size_t *out_length)
{
    uint8_t base[ROBOT_MOTION_RESULT_V2_WIRE_SIZE];
    uint8_t *p;
    size_t base_length = 0U;
    uint8_t i;
    RobotMotionStatus status;

    if ((r == NULL) || (d == NULL) || (out_data == NULL) || (out_length == NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_length = 0U;
    if (out_capacity < ROBOT_MOTION_V2_DIAGNOSTIC_WIRE_SIZE)
        return ROBOT_MOTION_STATUS_BAD_LENGTH;

    status = RobotMotionV2_EncodeResult(message_id, r, base, sizeof(base), &base_length);
    if (status != ROBOT_MOTION_STATUS_OK) return status;

    if (((d->rearm_block_mask & (uint8_t)~0x7FU) != 0U) ||
        ((d->candidate_mask & (uint8_t)~0x0FU) != 0U) ||
        (d->history_count > 64U) ||
        (d->tilt_reference_dot_abs < 0.0f) ||
        (finite_f32(d->tilt_reference_dot_abs) == 0U))
        return ROBOT_MOTION_STATUS_BAD_RESULT;
    for (i = 0U; i < 3U; i++)
    {
        if ((finite_f32(d->baseline[i]) == 0U) ||
            (finite_f32(d->residual[i]) == 0U))
            return ROBOT_MOTION_STATUS_BAD_RESULT;
    }
    if (((d->state_flags & ROBOT_MOTION_DIAG_STATE_COOLDOWN_ACTIVE) != 0U) !=
        ((d->rearm_block_mask & ROBOT_MOTION_DIAG_BLOCK_COOLDOWN) != 0U))
        return ROBOT_MOTION_STATUS_BAD_RESULT;

    (void)memcpy(out_data, base, base_length);
    out_data[1U] = ROBOT_MOTION_TYPE_MOTION_RESULT_V2_DIAGNOSTIC;
    wr16(out_data + 4U, ROBOT_MOTION_V2_DIAGNOSTIC_BODY_SIZE);
    p = out_data + ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_RESULT_V2_BODY_SIZE;
    wr32(p, d->last_accel_sample_sequence); p += 4U;
    wr32(p, d->last_rotation_sample_sequence); p += 4U;
    for (i = 0U; i < 3U; i++, p += 4U) wr_f32(p, d->baseline[i]);
    for (i = 0U; i < 3U; i++, p += 4U) wr_f32(p, d->residual[i]);
    wr_f32(p, d->tilt_reference_dot_abs); p += 4U;
    wr16(p, d->rearm_count); p += 2U;
    wr16(p, d->cooldown_remaining_ms); p += 2U;
    for (i = 0U; i < 3U; i++) *p++ = d->axis_trigger_count[i];
    *p++ = d->impact_trigger_count;
    *p++ = d->state_flags;
    *p++ = d->rearm_block_mask;
    *p++ = d->candidate_mask;
    *p++ = d->history_count;
    *out_length = ROBOT_MOTION_V2_DIAGNOSTIC_WIRE_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}
