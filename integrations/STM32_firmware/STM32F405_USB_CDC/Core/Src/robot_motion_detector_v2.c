#include "robot_motion_detector_v2.h"
#include "robot_motion_window_classifier.h"
#include "robot_motion_signal_preprocessor.h"

#include <string.h>

#define DEG_TO_RAD_F 0.01745329252f
#define ROTATION_DOT_MIN 0.0f
#define ROTATION_DOT_MAX 1.0f
#define GYRO_MAX_INTEGRATION_DT_NS 50000000ULL

static float abs_f(float value)
{
    return (value < 0.0f) ? -value : value;
}

static void trace_event(RobotMotionDetectorV2 *d,
                        uint16_t event_code,
                        uint32_t sample_sequence,
                        uint16_t sensor_id)
{
    if ((d != NULL) && (d->trace_fn != NULL))
        d->trace_fn(d->trace_context, event_code,
                    d->trace_message_id, sample_sequence, sensor_id);
}

static float sqrt_approx(float value)
{
    float estimate;
    uint8_t i;
    if (value <= 0.0f) return 0.0f;
    estimate = (value > 1.0f) ? value : 1.0f;
    for (i = 0U; i < 6U; i++)
        estimate = 0.5f * (estimate + (value / estimate));
    return estimate;
}

static void clear_candidates(RobotMotionDetectorV2 *d)
{
    uint8_t i;
    for (i = 0U; i < 3U; i++)
    {
        d->axis_trigger_count[i] = 0U;
        d->tilt_trigger_count[i] = 0U;
        d->tilt_axis_metric[i] = 0.0f;
        d->gyro_tilt_axis_metric[i] = 0.0f;
    }
    d->impact_trigger_count = 0U;
    d->gyro_trigger_count = 0U;
    d->pending_candidate_mask = 0U;
    d->pending_tilt = 0U;
    d->pending_linear_samples = 0U;
    d->pending_rotation_samples = 0U;
    d->pending_window_ready_logged = 0U;
    d->event_pending = 0U;
    d->pending_trigger_sensor_id = 0U;
    d->pending_trigger_sample_sequence = 0U;
    d->pending_trigger_timestamp_ns = 0U;
}

static void clear_event_windows(RobotMotionDetectorV2 *d)
{
    d->linear_window_count = 0U;
    d->linear_window_next = 0U;
    d->rotation_window_count = 0U;
    d->rotation_window_next = 0U;
}

void RobotMotionDetectorV2_Init(RobotMotionDetectorV2 *d)
{
    if (d == NULL) return;
    (void)memset(d, 0, sizeof(*d));
    d->diagnostic.tilt_reference_dot_abs = 1.0f;
}

void RobotMotionDetectorV2_Reset(RobotMotionDetectorV2 *d)
{
    RobotMotionDetectorV2_Init(d);
}

void RobotMotionDetectorV2_GetDiagnostic(
                                        const RobotMotionDetectorV2 *d,
                                        uint64_t now_timestamp_ns,
                                        RobotMotionDetectorV2Diagnostic *out)
{
    uint64_t remaining_ns;
    uint64_t remaining_ms;
    uint8_t i;

    if ((d == NULL) || (out == NULL)) return;
    *out = d->diagnostic;
    out->rearm_count = d->rearm_count;
    out->history_count = d->history_count;
    out->state_flags = 0U;

    if (d->detector_latched != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_LATCHED;
    if (d->tilt_active != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_TILT_ACTIVE;
    if (d->reference_quaternion_valid != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_REFERENCE_VALID;
    if (d->baseline_ready != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_BASELINE_READY;
    if (d->last_rotation_valid != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_ROTATION_VALID;
    if (d->last_accel_valid != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_ACCEL_VALID;
    if (d->gravity_reference_valid != 0U)
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_GRAVITY_REFERENCE_VALID;

    out->rearm_block_mask &= (uint8_t)~(ROBOT_MOTION_DIAG_BLOCK_TILT |
                                        ROBOT_MOTION_DIAG_BLOCK_COOLDOWN);
    out->cooldown_remaining_ms = 0U;

    if ((d->detector_latched != 0U) && (d->tilt_active != 0U))
        out->rearm_block_mask |= ROBOT_MOTION_DIAG_BLOCK_TILT;

    if ((d->detector_latched != 0U) && (now_timestamp_ns < d->cooldown_until_ns))
    {
        remaining_ns = d->cooldown_until_ns - now_timestamp_ns;
        remaining_ms = (remaining_ns + 999999ULL) / 1000000ULL;
        if (remaining_ms > 65535ULL) remaining_ms = 65535ULL;
        out->cooldown_remaining_ms = (uint16_t)remaining_ms;
        out->state_flags |= ROBOT_MOTION_DIAG_STATE_COOLDOWN_ACTIVE;
        out->rearm_block_mask |= ROBOT_MOTION_DIAG_BLOCK_COOLDOWN;
    }

    for (i = 0U; i < 3U; i++)
        out->residual[i] = d->latest_linear_residual[i];
}

static void push_history(RobotMotionDetectorV2 *d,
                         const float sample[3],
                         uint16_t window)
{
    uint8_t i;
    if (window > ROBOT_MOTION_DETECTOR_HISTORY_MAX)
        window = ROBOT_MOTION_DETECTOR_HISTORY_MAX;
    for (i = 0U; i < 3U; i++)
        d->accel_history[d->history_next][i] = sample[i];
    d->history_next++;
    if (d->history_next >= window)
        d->history_next = 0U;
    if (d->history_count < window)
        d->history_count++;
}

static void calculate_baseline(const RobotMotionDetectorV2 *d,
                               float baseline[3])
{
    uint8_t i;
    uint8_t j;
    for (i = 0U; i < 3U; i++)
    {
        float sum = 0.0f;
        for (j = 0U; j < d->history_count; j++)
            sum += d->accel_history[j][i];
        baseline[i] = (d->history_count > 0U) ?
                      (sum / (float)d->history_count) : 0.0f;
    }
}

static void push_linear_window(RobotMotionDetectorV2 *d,
                               const float residual[3],
                               uint32_t sequence,
                               uint64_t timestamp_ns)
{
    uint8_t i;
    RobotMotionDetectorV2VectorSample *sample =
        &d->linear_window[d->linear_window_next];

    for (i = 0U; i < 3U; i++)
        sample->values[i] = residual[i];
    sample->sample_sequence = sequence;
    sample->timestamp_ns = timestamp_ns;

    d->linear_window_next++;
    if (d->linear_window_next >= ROBOT_MOTION_DETECTOR_EVENT_WINDOW)
        d->linear_window_next = 0U;
    if (d->linear_window_count < ROBOT_MOTION_DETECTOR_EVENT_WINDOW)
        d->linear_window_count++;
}

static void push_rotation_window(RobotMotionDetectorV2 *d,
                                 const float q[4],
                                 uint32_t sequence,
                                 uint64_t timestamp_ns)
{
    uint8_t i;
    RobotMotionDetectorV2RotationSample *sample =
        &d->rotation_window[d->rotation_window_next];

    for (i = 0U; i < 4U; i++)
        sample->quaternion[i] = q[i];
    sample->sample_sequence = sequence;
    sample->timestamp_ns = timestamp_ns;

    d->rotation_window_next++;
    if (d->rotation_window_next >= ROBOT_MOTION_DETECTOR_EVENT_WINDOW)
        d->rotation_window_next = 0U;
    if (d->rotation_window_count < ROBOT_MOTION_DETECTOR_EVENT_WINDOW)
        d->rotation_window_count++;
}

static void mark_pending(RobotMotionDetectorV2 *d,
                         uint8_t candidate_mask,
                         uint8_t tilt,
                         uint8_t initial_linear_samples,
                         uint8_t initial_rotation_samples,
                         uint16_t sensor_id,
                         uint32_t sequence,
                         uint64_t timestamp_ns)
{
    if (d->detector_latched != 0U) return;

    if (d->event_pending == 0U)
    {
        d->pending_trigger_sensor_id = sensor_id;
        d->pending_trigger_sample_sequence = sequence;
        d->pending_trigger_timestamp_ns = timestamp_ns;
        trace_event(d, ROBOT_MOTION_TRACE_TRIGGER_MARKED, sequence, sensor_id);
        d->pending_linear_samples = initial_linear_samples;
        d->pending_rotation_samples = initial_rotation_samples;
    }

    d->event_pending = 1U;
    d->pending_candidate_mask |= candidate_mask;
    if (tilt != 0U)
        d->pending_tilt = 1U;
}

static void latch_event(RobotMotionDetectorV2 *d,
                        const RobotMotionConfig *config,
                        uint64_t timestamp_ns,
                        uint16_t event_type,
                        uint8_t axis_id)
{
    d->detector_latched = 1U;
    d->rearm_count = 0U;
    d->cooldown_until_ns = timestamp_ns +
                           ((uint64_t)config->cooldown_ms * 1000000ULL);
    d->latched_event_type = event_type;
    d->latched_axis_id = axis_id;
    d->latched_requires_negative_z =
        (uint8_t)(((event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION) ||
                   (event_type == ROBOT_MOTION_V2_EVENT_IMPACT)) &&
                  (axis_id == ROBOT_MOTION_V2_AXIS_Z));
    d->latched_negative_z_seen = 0U;
    clear_candidates(d);
}

static void update_directional_rearm(RobotMotionDetectorV2 *d,
                                     const RobotMotionConfig *config,
                                     const float residual[3],
                                     uint8_t *all_rearmed,
                                     uint8_t *block_mask)
{
    if (d->latched_requires_negative_z != 0U)
    {
        if (residual[2] <= -config->axis_rearm_mps2[2])
            d->latched_negative_z_seen = 1U;
        if (d->latched_negative_z_seen == 0U)
        {
            *all_rearmed = 0U;
            *block_mask |= ROBOT_MOTION_DIAG_BLOCK_RELEASE_DIRECTION;
        }
    }
}

static uint8_t normalize_quaternion(float q[4])
{
    float norm_squared = (q[0] * q[0]) + (q[1] * q[1]) +
                         (q[2] * q[2]) + (q[3] * q[3]);
    float inverse_norm;
    uint8_t i;

    if ((norm_squared < 0.5f) || (norm_squared > 1.5f))
        return 0U;

    inverse_norm = 1.0f / sqrt_approx(norm_squared);
    for (i = 0U; i < 4U; i++)
        q[i] *= inverse_norm;
    return 1U;
}

static float quaternion_cos_threshold(float full_angle_deg)
{
    const float pi = 3.14159265359f;
    float quarter_angle = 0.25f * full_angle_deg * DEG_TO_RAD_F;
    float product = quarter_angle * (pi - quarter_angle);
    float sin_quarter = (16.0f * product) /
                        ((5.0f * pi * pi) - (4.0f * product));
    return 1.0f - (2.0f * sin_quarter * sin_quarter);
}

static uint8_t normalize_vector3(float value[3])
{
    float norm_squared = (value[0] * value[0]) +
                         (value[1] * value[1]) +
                         (value[2] * value[2]);
    float inverse_norm;

    if (norm_squared < 1.0e-6f)
        return 0U;
    inverse_norm = 1.0f / sqrt_approx(norm_squared);
    value[0] *= inverse_norm;
    value[1] *= inverse_norm;
    value[2] *= inverse_norm;
    return 1U;
}

static float dot_vector3(const float a[3], const float b[3])
{
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

static void cross_vector3(const float a[3], const float b[3], float out[3])
{
    out[0] = (a[1] * b[2]) - (a[2] * b[1]);
    out[1] = (a[2] * b[0]) - (a[0] * b[2]);
    out[2] = (a[0] * b[1]) - (a[1] * b[0]);
}

/*
 * Android rotation-vector quaternion [x,y,z,w] maps device coordinates to
 * world coordinates. R(q)^T * world_up is gravity expressed in device axes.
 * Yaw about world-up leaves this vector unchanged.
 */
static void quaternion_gravity_direction(const float q[4], float gravity[3])
{
    gravity[0] = 2.0f * ((q[0] * q[2]) - (q[3] * q[1]));
    gravity[1] = 2.0f * ((q[1] * q[2]) + (q[3] * q[0]));
    gravity[2] = 1.0f - (2.0f * ((q[0] * q[0]) + (q[1] * q[1])));
    (void)normalize_vector3(gravity);
}

static void set_reference_gravity_direction(RobotMotionDetectorV2 *d,
                                             const float candidate[3])
{
    uint8_t i;
    if ((d == NULL) || (candidate == NULL) ||
        (d->reference_gravity_direction_valid != 0U))
        return;

    for (i = 0U; i < 3U; i++)
        d->reference_gravity_direction[i] = candidate[i];
    if (normalize_vector3(d->reference_gravity_direction) == 0U)
        return;

    d->reference_gravity_direction_valid = 1U;
    for (i = 0U; i < 3U; i++)
        d->gyro_gravity_direction[i] = d->reference_gravity_direction[i];
    d->gyro_gravity_direction_valid = 1U;
    /* Do not integrate a gyro interval that predates this reference. */
    d->gyro_previous_valid = 0U;
}

/* Return cos(tilt angle), not cos(half-angle) as for quaternion dot products. */
static float gravity_cos_threshold(float full_angle_deg)
{
    float quaternion_dot = quaternion_cos_threshold(full_angle_deg);
    return (2.0f * quaternion_dot * quaternion_dot) - 1.0f;
}

static float gravity_direction_metric(const float reference[3],
                                      const float current[3],
                                      float metric[3])
{
    float dot = dot_vector3(reference, current);
    if (dot > 1.0f) dot = 1.0f;
    if (dot < -1.0f) dot = -1.0f;
    cross_vector3(reference, current, metric);
    metric[0] = abs_f(metric[0]);
    metric[1] = abs_f(metric[1]);
    metric[2] = abs_f(metric[2]);
    return dot;
}

static void process_rotation_vector(RobotMotionDetectorV2 *d,
                                    const RobotMotionConfig *config,
                                    const RobotMotionImuRecord *r)
{
    float q[4];
    float gravity[3];
    float quaternion_dot;
    float gravity_dot;
    float enter_dot;
    float clear_dot;
    uint8_t i;
    uint8_t dominant = 0U;
    uint8_t pending_before = d->event_pending;

    d->diagnostic.last_rotation_sample_sequence = r->sample_sequence;
    d->last_rotation_valid = 0U;
    if ((r->value_count < 4U) || (r->has_nonfinite_value != 0U))
        return;

    for (i = 0U; i < 4U; i++)
        q[i] = r->values[i];
    if (normalize_quaternion(q) == 0U)
        return;

    quaternion_gravity_direction(q, gravity);

    if (d->reference_quaternion_valid == 0U)
    {
        for (i = 0U; i < 4U; i++)
            d->reference_quaternion[i] = q[i];
        d->reference_quaternion_valid = 1U;
        set_reference_gravity_direction(d, gravity);
        for (i = 0U; i < 3U; i++)
            d->gyro_gravity_direction[i] = gravity[i];
        d->gyro_gravity_direction_valid = 1U;
        d->gyro_previous_valid = 0U;
        d->last_rotation_valid = 1U;
        d->diagnostic.tilt_reference_dot_abs = 1.0f;
        d->tilt_active = (d->gyro_tilt_active != 0U) ? 1U : 0U;
        push_rotation_window(d, q, r->sample_sequence, r->event_timestamp_ns);
        if ((pending_before != 0U) &&
            (d->pending_rotation_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
            d->pending_rotation_samples++;
        return;
    }

    quaternion_dot = (q[0] * d->reference_quaternion[0]) +
                     (q[1] * d->reference_quaternion[1]) +
                     (q[2] * d->reference_quaternion[2]) +
                     (q[3] * d->reference_quaternion[3]);
    quaternion_dot = abs_f(quaternion_dot);
    if (quaternion_dot > ROTATION_DOT_MAX)
        quaternion_dot = ROTATION_DOT_MAX;
    if (quaternion_dot < ROTATION_DOT_MIN)
        quaternion_dot = ROTATION_DOT_MIN;

    d->last_rotation_valid = 1U;
    /* This diagnostic remains the documented absolute quaternion dot. */
    d->diagnostic.tilt_reference_dot_abs = quaternion_dot;

    if (d->reference_gravity_direction_valid == 0U)
        set_reference_gravity_direction(d, gravity);
    if (d->reference_gravity_direction_valid == 0U)
        return;

    /*
     * Rebase the gyro-propagated gravity estimate to each valid fused
     * orientation sample. This limits gyro drift while retaining a
     * high-rate tilt estimate between Rotation Vector updates.
     */
    for (i = 0U; i < 3U; i++)
        d->gyro_gravity_direction[i] = gravity[i];
    d->gyro_gravity_direction_valid = 1U;

    gravity_dot = gravity_direction_metric(
        d->reference_gravity_direction, gravity, d->tilt_axis_metric);
    if (d->tilt_axis_metric[1] > d->tilt_axis_metric[dominant])
        dominant = 1U;
    if (d->tilt_axis_metric[2] > d->tilt_axis_metric[dominant])
        dominant = 2U;

    enter_dot = gravity_cos_threshold(config->tilt_threshold_deg);
    clear_dot = gravity_cos_threshold(config->tilt_threshold_deg * 0.6f);

    if (d->rotation_tilt_active == 0U)
    {
        if (gravity_dot <= enter_dot)
            d->rotation_tilt_active = 1U;
    }
    else if (gravity_dot > clear_dot)
    {
        d->rotation_tilt_active = 0U;
    }
    d->tilt_active = ((d->rotation_tilt_active != 0U) ||
                      (d->gyro_tilt_active != 0U)) ? 1U : 0U;

    push_rotation_window(d, q, r->sample_sequence, r->event_timestamp_ns);
    if ((pending_before != 0U) &&
        (d->pending_rotation_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
        d->pending_rotation_samples++;

    if (d->detector_latched != 0U)
        return;

    if (d->rotation_tilt_active == 0U)
    {
        for (i = 0U; i < 3U; i++)
            d->tilt_trigger_count[i] = 0U;
        return;
    }

    for (i = 0U; i < 3U; i++)
        if (i != dominant) d->tilt_trigger_count[i] = 0U;
    if (d->tilt_trigger_count[dominant] < 255U)
        d->tilt_trigger_count[dominant]++;

    if (d->tilt_trigger_count[dominant] >= config->trigger_samples)
        mark_pending(d, 0U, 1U, 0U,
                     d->tilt_trigger_count[dominant],
                     ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR,
                     r->sample_sequence, r->event_timestamp_ns);
}

static void process_gyroscope(RobotMotionDetectorV2 *d,
                               const RobotMotionConfig *config,
                               const RobotMotionImuRecord *r)
{
    float rate[3];
    float midpoint_rate[3];
    float cross[3];
    float gravity_dot;
    float enter_dot;
    float clear_dot;
    uint64_t dt_ns;
    uint8_t i;

    if ((r->value_count < 3U) || (r->has_nonfinite_value != 0U))
        return;

    for (i = 0U; i < 3U; i++)
    {
        rate[i] = r->values[i];
        if ((r->sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED) &&
            ((r->sample_flags & ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT) != 0U) &&
            (r->value_count >= 6U))
            rate[i] -= r->values[i + 3U];
    }

    if (d->reference_gravity_direction_valid == 0U)
    {
        /* Wait for the startup gravity/orientation reference before integrating. */
        for (i = 0U; i < 3U; i++)
            d->gyro_previous_rate[i] = rate[i];
        d->gyro_previous_timestamp_ns = r->event_timestamp_ns;
        d->gyro_previous_valid = 1U;
        return;
    }

    if (d->gyro_gravity_direction_valid == 0U)
    {
        for (i = 0U; i < 3U; i++)
            d->gyro_gravity_direction[i] =
                d->reference_gravity_direction[i];
        d->gyro_gravity_direction_valid = 1U;
    }

    if ((d->gyro_previous_valid != 0U) &&
        (r->event_timestamp_ns > d->gyro_previous_timestamp_ns))
    {
        dt_ns = r->event_timestamp_ns - d->gyro_previous_timestamp_ns;
        if (dt_ns <= GYRO_MAX_INTEGRATION_DT_NS)
        {
            float dt = (float)dt_ns * 1.0e-9f;
            for (i = 0U; i < 3U; i++)
                midpoint_rate[i] =
                    0.5f * (d->gyro_previous_rate[i] + rate[i]);

            /*
             * In the rotating device frame, gravity evolves as
             * dg/dt = -omega x g. The component of omega parallel to
             * gravity (yaw) therefore contributes exactly zero tilt rate.
             */
            cross_vector3(midpoint_rate, d->gyro_gravity_direction, cross);
            for (i = 0U; i < 3U; i++)
                d->gyro_gravity_direction[i] -= cross[i] * dt;
            if (normalize_vector3(d->gyro_gravity_direction) == 0U)
            {
                d->gyro_gravity_direction_valid = 0U;
                d->gyro_previous_valid = 0U;
                return;
            }
        }
        else
        {
            /* A transport/batching gap is not integrated as physical rotation. */
            for (i = 0U; i < 3U; i++)
                d->gyro_previous_rate[i] = rate[i];
            d->gyro_previous_timestamp_ns = r->event_timestamp_ns;
            return;
        }
    }

    for (i = 0U; i < 3U; i++)
        d->gyro_previous_rate[i] = rate[i];
    d->gyro_previous_timestamp_ns = r->event_timestamp_ns;
    d->gyro_previous_valid = 1U;

    gravity_dot = gravity_direction_metric(
        d->reference_gravity_direction,
        d->gyro_gravity_direction,
        d->gyro_tilt_axis_metric);
    for (i = 0U; i < 3U; i++)
        d->tilt_axis_metric[i] = d->gyro_tilt_axis_metric[i];

    enter_dot = gravity_cos_threshold(config->tilt_threshold_deg);
    clear_dot = gravity_cos_threshold(config->tilt_threshold_deg * 0.6f);

    if (gravity_dot <= enter_dot)
    {
        d->gyro_tilt_active = 1U;
        if (d->gyro_trigger_count < 255U)
            d->gyro_trigger_count++;
    }
    else if ((d->gyro_tilt_active != 0U) && (gravity_dot > clear_dot))
    {
        d->gyro_tilt_active = 0U;
        d->gyro_trigger_count = 0U;
    }

    d->tilt_active = ((d->rotation_tilt_active != 0U) ||
                      (d->gyro_tilt_active != 0U)) ? 1U : 0U;

    if ((d->detector_latched == 0U) &&
        (d->gyro_tilt_active != 0U) &&
        (d->gyro_trigger_count >= config->trigger_samples))
    {
        mark_pending(d, 0U, 1U,
                     ROBOT_MOTION_DETECTOR_EVENT_WINDOW,
                     ROBOT_MOTION_DETECTOR_EVENT_WINDOW,
                     r->sensor_id, r->sample_sequence,
                     r->event_timestamp_ns);
    }
}

static void reset_after_rearm(RobotMotionDetectorV2 *d,
                              const float sample[3],
                              const RobotMotionConfig *config)
{
    uint8_t i;

    d->detector_latched = 0U;
    d->rearm_count = 0U;
    d->latched_event_type = ROBOT_MOTION_V2_EVENT_NONE;
    d->latched_axis_id = ROBOT_MOTION_V2_AXIS_NONE;
    d->latched_requires_negative_z = 0U;
    d->latched_negative_z_seen = 0U;
    d->history_count = 0U;
    d->history_next = 0U;
    d->baseline_ready = 0U;
    d->gyro_previous_valid = 0U;
    d->gyro_tilt_active = 0U;
    d->rotation_tilt_active = 0U;
    d->tilt_active = 0U;
    if (d->reference_gravity_direction_valid != 0U)
    {
        for (i = 0U; i < 3U; i++)
            d->gyro_gravity_direction[i] =
                d->reference_gravity_direction[i];
        d->gyro_gravity_direction_valid = 1U;
    }
    else
    {
        d->gyro_gravity_direction_valid = 0U;
    }
    for (i = 0U; i < 3U; i++)
        d->gyro_tilt_axis_metric[i] = 0.0f;
    clear_candidates(d);
    clear_event_windows(d);
    push_history(d, sample, config->baseline_window_samples);

    for (i = 0U; i < 3U; i++)
    {
        d->diagnostic.baseline[i] = sample[i];
        d->diagnostic.residual[i] = 0.0f;
        d->latest_linear_residual[i] = 0.0f;
        d->diagnostic.axis_trigger_count[i] = 0U;
    }
    d->diagnostic.candidate_mask = 0U;
    d->diagnostic.rearm_block_mask = 0U;
    d->diagnostic.impact_trigger_count = 0U;
}

static void process_linear_vector(RobotMotionDetectorV2 *d,
                                  const RobotMotionConfig *config,
                                  const RobotMotionImuRecord *r,
                                  const float sample[3],
                                  uint16_t trigger_sensor_id)
{
    float baseline[3];
    float residual[3];
    float magnitude_squared = 0.0f;
    float impact_threshold_squared;
    float impact_rearm_squared;
    uint8_t i;
    uint8_t candidate_mask = 0U;
    uint8_t all_rearmed = 1U;
    uint8_t triggered_mask = 0U;
    uint8_t pending_before = d->event_pending;

    d->diagnostic.last_accel_sample_sequence = r->sample_sequence;
    d->last_accel_valid = 1U;

    if ((d->history_count < config->baseline_window_samples) &&
        (d->detector_latched != 0U))
    {
        uint8_t block_mask = 0U;
        float impact_rearm_squared =
            config->impact_rearm_mps2 * config->impact_rearm_mps2;
        uint8_t all_rearmed = 1U;

        /*
         * A TILT event can latch before the first linear-acceleration sample.
         * Do not learn a new baseline while latched: that could absorb the
         * remaining lift/lower motion and falsely satisfy rearm.
         */
        for (i = 0U; i < 3U; i++)
        {
            residual[i] = sample[i];
            d->diagnostic.baseline[i] = 0.0f;
            d->diagnostic.residual[i] = residual[i];
            d->latest_linear_residual[i] = residual[i];
            d->diagnostic.axis_trigger_count[i] = d->axis_trigger_count[i];
            magnitude_squared += residual[i] * residual[i];
            if (abs_f(residual[i]) > config->axis_rearm_mps2[i])
            {
                all_rearmed = 0U;
                block_mask |= (uint8_t)(1U << i);
            }
        }
        push_linear_window(d, residual, r->sample_sequence, r->event_timestamp_ns);
        if ((pending_before != 0U) &&
            (d->pending_linear_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
            d->pending_linear_samples++;
        d->latest_linear_valid = 1U;
        if (magnitude_squared > impact_rearm_squared)
        {
            all_rearmed = 0U;
            block_mask |= ROBOT_MOTION_DIAG_BLOCK_IMPACT;
        }
        update_directional_rearm(d, config, residual, &all_rearmed, &block_mask);
        if (d->tilt_active != 0U)
        {
            all_rearmed = 0U;
            block_mask |= ROBOT_MOTION_DIAG_BLOCK_TILT;
        }
        if (r->event_timestamp_ns < d->cooldown_until_ns)
            block_mask |= ROBOT_MOTION_DIAG_BLOCK_COOLDOWN;
        d->diagnostic.rearm_block_mask = block_mask;
        d->diagnostic.candidate_mask = 0U;
        if (all_rearmed != 0U)
        {
            if (d->rearm_count < 65535U) d->rearm_count++;
        }
        else
        {
            d->rearm_count = 0U;
        }
        if ((d->rearm_count >= config->rearm_samples) &&
            (r->event_timestamp_ns >= d->cooldown_until_ns))
            reset_after_rearm(d, sample, config);
        return;
    }

    if (d->history_count < config->baseline_window_samples)
    {
        push_history(d, sample, config->baseline_window_samples);
        calculate_baseline(d, baseline);
        for (i = 0U; i < 3U; i++)
        {
            residual[i] = sample[i] - baseline[i];
            d->diagnostic.baseline[i] = baseline[i];
            d->diagnostic.residual[i] = residual[i];
            d->latest_linear_residual[i] = residual[i];
            d->diagnostic.axis_trigger_count[i] = d->axis_trigger_count[i];
        }
        d->baseline_ready =
            (d->history_count >= config->baseline_window_samples) ? 1U : 0U;
        push_linear_window(d, residual, r->sample_sequence, r->event_timestamp_ns);
        if ((pending_before != 0U) &&
            (d->pending_linear_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
            d->pending_linear_samples++;
        d->latest_linear_valid = 1U;
        d->diagnostic.candidate_mask = 0U;
        d->diagnostic.impact_trigger_count = d->impact_trigger_count;
        return;
    }

    calculate_baseline(d, baseline);
    for (i = 0U; i < 3U; i++)
    {
        residual[i] = sample[i] - baseline[i];
        magnitude_squared += residual[i] * residual[i];
        d->diagnostic.baseline[i] = baseline[i];
        d->diagnostic.residual[i] = residual[i];
        d->latest_linear_residual[i] = residual[i];
    }
    d->baseline_ready = 1U;
    d->latest_linear_valid = 1U;
    push_linear_window(d, residual, r->sample_sequence, r->event_timestamp_ns);
    if ((pending_before != 0U) &&
        (d->pending_linear_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
        d->pending_linear_samples++;

    impact_threshold_squared = config->impact_threshold_mps2 *
                               config->impact_threshold_mps2;
    impact_rearm_squared = config->impact_rearm_mps2 *
                           config->impact_rearm_mps2;

    for (i = 0U; i < 3U; i++)
    {
        if (abs_f(residual[i]) > config->axis_rearm_mps2[i])
            candidate_mask |= (uint8_t)(1U << i);
    }
    if (magnitude_squared > impact_rearm_squared)
        candidate_mask |= ROBOT_MOTION_DIAG_CANDIDATE_IMPACT;
    d->diagnostic.candidate_mask = candidate_mask;

    if (d->detector_latched != 0U)
    {
        uint8_t block_mask = 0U;
        float rearm_magnitude_squared = 0.0f;

        /*
         * Rearm is evaluated against the compensated physical signal itself,
         * not the adaptive detection baseline/residual. Detection and release
         * therefore cannot cancel each other through a shifted baseline.
         */
        for (i = 0U; i < 3U; i++)
        {
            rearm_magnitude_squared += sample[i] * sample[i];
            if (abs_f(sample[i]) > config->axis_rearm_mps2[i])
            {
                all_rearmed = 0U;
                block_mask |= (uint8_t)(1U << i);
            }
            d->diagnostic.axis_trigger_count[i] = d->axis_trigger_count[i];
        }

        if (rearm_magnitude_squared > impact_rearm_squared)
        {
            all_rearmed = 0U;
            block_mask |= ROBOT_MOTION_DIAG_BLOCK_IMPACT;
        }
        update_directional_rearm(d, config, sample, &all_rearmed, &block_mask);
        if (d->tilt_active != 0U)
        {
            all_rearmed = 0U;
            block_mask |= ROBOT_MOTION_DIAG_BLOCK_TILT;
        }
        if (r->event_timestamp_ns < d->cooldown_until_ns)
            block_mask |= ROBOT_MOTION_DIAG_BLOCK_COOLDOWN;

        d->diagnostic.rearm_block_mask = block_mask;
        d->diagnostic.impact_trigger_count = d->impact_trigger_count;

        if (all_rearmed != 0U)
        {
            if (d->rearm_count < 65535U) d->rearm_count++;
        }
        else
        {
            d->rearm_count = 0U;
        }

        if ((d->rearm_count >= config->rearm_samples) &&
            (r->event_timestamp_ns >= d->cooldown_until_ns))
            reset_after_rearm(d, sample, config);
        return;
    }

    for (i = 0U; i < 3U; i++)
    {
        if (abs_f(residual[i]) >= config->axis_threshold_mps2[i])
        {
            if (d->axis_trigger_count[i] < 255U)
                d->axis_trigger_count[i]++;
        }
        else
        {
            d->axis_trigger_count[i] = 0U;
        }

        if (d->axis_trigger_count[i] >= config->trigger_samples)
            triggered_mask |= (uint8_t)(1U << i);

        d->diagnostic.axis_trigger_count[i] = d->axis_trigger_count[i];
    }

    if (magnitude_squared >= impact_threshold_squared)
    {
        if (d->impact_trigger_count < 255U)
            d->impact_trigger_count++;
    }
    else
    {
        d->impact_trigger_count = 0U;
    }

    if (d->impact_trigger_count >= config->trigger_samples)
        triggered_mask |= ROBOT_MOTION_DIAG_CANDIDATE_IMPACT;

    d->diagnostic.impact_trigger_count = d->impact_trigger_count;
    d->diagnostic.rearm_block_mask = 0U;

    if (triggered_mask != 0U)
    {
        uint8_t seed_samples = d->impact_trigger_count;
        for (i = 0U; i < 3U; i++)
            if (d->axis_trigger_count[i] > seed_samples)
                seed_samples = d->axis_trigger_count[i];
        if (seed_samples > ROBOT_MOTION_DETECTOR_EVENT_WINDOW)
            seed_samples = ROBOT_MOTION_DETECTOR_EVENT_WINDOW;
        mark_pending(d, triggered_mask, 0U, seed_samples, 0U,
                     trigger_sensor_id, r->sample_sequence,
                     r->event_timestamp_ns);
    }

    /*
     * Do not absorb a movement into the idle baseline. The baseline tracks
     * only quiet linear-acceleration samples before an event is pending.
     */
    if ((candidate_mask == 0U) && (d->event_pending == 0U))
    {
        push_history(d, sample, config->baseline_window_samples);
        calculate_baseline(d, baseline);
        for (i = 0U; i < 3U; i++)
            d->diagnostic.baseline[i] = baseline[i];
    }
}

static void process_raw_accelerometer(RobotMotionDetectorV2 *d,
                                      const RobotMotionConfig *config,
                                      const RobotMotionImuRecord *r)
{
    float sample[3];

    if (RobotMotionSignal_PrepareRawAcceleration(
            r, 0, 0U, 0U, r->event_timestamp_ns,
            sample, 0) == 0U)
        return;

    d->diagnostic.last_accel_sample_sequence = r->sample_sequence;
    d->last_accel_valid = 1U;

    /*
     * Capture one sensor-frame gravity vector while the handset is stationary
     * at startup. Never rotate, refresh or adapt this reference during an
     * event/latch. This keeps the rearm reference independent of event motion.
     */
    if (d->gravity_reference_valid == 0U)
    {
        for (uint8_t i = 0U; i < 3U; i++)
            d->gravity_reference_sum[i] += sample[i];
        if (d->gravity_reference_count < config->baseline_window_samples)
            d->gravity_reference_count++;
        if (d->gravity_reference_count >= config->baseline_window_samples)
        {
            for (uint8_t i = 0U; i < 3U; i++)
                d->gravity_reference[i] =
                    d->gravity_reference_sum[i] /
                    (float)d->gravity_reference_count;
            d->gravity_reference_valid = 1U;
            set_reference_gravity_direction(d, d->gravity_reference);
        }
        return;
    }

    for (uint8_t i = 0U; i < 3U; i++)
        sample[i] -= d->gravity_reference[i];
    process_linear_vector(d, config, r, sample, r->sensor_id);
}

static void classify_pending_event(RobotMotionDetectorV2 *d,
                                   const RobotMotionConfig *config,
                                   uint64_t now_timestamp_ns,
                                   RobotMotionDetectorV2Result *result)
{
    RobotMotionWindowProfile linear_profile;
    float rotation_energy[3] = {0.0f, 0.0f, 0.0f};
    float best_score = -1.0f;
    uint8_t i;
    uint8_t j;
    uint8_t dominant_axis = 0U;
    uint16_t event_type = ROBOT_MOTION_V2_EVENT_NONE;
    uint8_t axis_id = ROBOT_MOTION_V2_AXIS_NONE;
    uint8_t axis_mask = (uint8_t)(d->pending_candidate_mask & 0x07U);
    uint8_t profile_mask = axis_mask;
    uint8_t impact_triggered =
        (uint8_t)((d->pending_candidate_mask &
                   ROBOT_MOTION_DIAG_CANDIDATE_IMPACT) != 0U);
    uint8_t window_expired = 0U;

    if (d->event_pending == 0U)
        return;
    if ((now_timestamp_ns >= d->pending_trigger_timestamp_ns) &&
        ((now_timestamp_ns - d->pending_trigger_timestamp_ns) >=
         ROBOT_MOTION_DETECTOR_WINDOW_TIMEOUT_NS))
        window_expired = 1U;
    if ((window_expired == 0U) &&
        ((d->latest_linear_valid != 0U) ||
         (d->direct_linear_acceleration_seen != 0U)) &&
        (d->pending_linear_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
        return;
    if ((window_expired == 0U) &&
        (d->reference_quaternion_valid != 0U) &&
        (d->pending_rotation_samples < ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
        return;
    if ((d->latest_linear_valid == 0U) && (d->pending_tilt == 0U))
        return;

    if (d->pending_window_ready_logged == 0U)
    {
        trace_event(d, ROBOT_MOTION_TRACE_WINDOW_READY,
                    d->pending_trigger_sample_sequence,
                    d->pending_trigger_sensor_id);
        d->pending_window_ready_logged = 1U;
    }

    if (impact_triggered != 0U)
        profile_mask = 0x07U;
    (void)RobotMotionWindowClassifier_Analyze(
        d->linear_window, d->linear_window_count,
        config->axis_threshold_mps2, profile_mask, &linear_profile);

    if ((d->pending_trigger_sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED) ||
        (d->pending_trigger_sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE))
    {
        /* Gyro and quaternion paths classify the same gravity-direction change. */
        for (i = 0U; i < 3U; i++)
            rotation_energy[i] =
                d->gyro_tilt_axis_metric[i] * d->gyro_tilt_axis_metric[i];
    }
    else if (d->reference_gravity_direction_valid != 0U)
    {
        for (i = 0U; i < d->rotation_window_count; i++)
        {
            float gravity[3];
            float metric[3];
            quaternion_gravity_direction(
                d->rotation_window[i].quaternion, gravity);
            (void)gravity_direction_metric(
                d->reference_gravity_direction, gravity, metric);
            for (j = 0U; j < 3U; j++)
                rotation_energy[j] += metric[j] * metric[j];
        }
    }

    /*
     * IMPACT remains a vector-magnitude event in the V2 wire contract.
     * For axis-deviation events, choose the strongest normalized XYZ profile.
     * Z is not privileged: a Z candidate must compete with X and Y using the
     * same threshold-normalized window energy as every other axis.
     */
    if (impact_triggered != 0U)
    {
        event_type = ROBOT_MOTION_V2_EVENT_IMPACT;
        if (linear_profile.valid != 0U)
        {
            dominant_axis = linear_profile.dominant_axis;
            axis_id = (uint8_t)(ROBOT_MOTION_V2_AXIS_X + dominant_axis);
            if (linear_profile.dominant_sign < 0)
                axis_id = (uint8_t)(axis_id + 3U);
        }
    }
    else if ((axis_mask != 0U) && (linear_profile.valid != 0U))
    {
        dominant_axis = linear_profile.dominant_axis;
        best_score = linear_profile.normalized_score[dominant_axis];
        event_type = ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION;
        axis_id = (uint8_t)(ROBOT_MOTION_V2_AXIS_X + dominant_axis);
        if (linear_profile.dominant_sign < 0)
            axis_id = (uint8_t)(axis_id + 3U);
    }
    else if (d->pending_tilt != 0U)
    {
        for (i = 0U; i < 3U; i++)
        {
            if (rotation_energy[i] > best_score)
            {
                best_score = rotation_energy[i];
                dominant_axis = i;
            }
        }
        event_type = ROBOT_MOTION_V2_EVENT_TILT;
        axis_id = (uint8_t)(ROBOT_MOTION_V2_AXIS_X + dominant_axis);
    }

    if (event_type == ROBOT_MOTION_V2_EVENT_NONE)
    {
        trace_event(d, ROBOT_MOTION_TRACE_CLASSIFICATION_DONE,
                    d->pending_trigger_sample_sequence,
                    d->pending_trigger_sensor_id);
        return;
    }

    result->event_type = event_type;
    result->axis_id = axis_id;
    result->trigger_sensor_id = d->pending_trigger_sensor_id;
    result->trigger_sample_sequence = d->pending_trigger_sample_sequence;
    result->trigger_event_timestamp_ns = d->pending_trigger_timestamp_ns;

    /* Avoid a zero timestamp being passed to the V2 result encoder. */
    if (result->trigger_event_timestamp_ns == 0U)
    {
        result->event_type = ROBOT_MOTION_V2_EVENT_NONE;
        result->axis_id = ROBOT_MOTION_V2_AXIS_NONE;
        result->trigger_sensor_id = 0U;
        result->trigger_sample_sequence = 0U;
        trace_event(d, ROBOT_MOTION_TRACE_CLASSIFICATION_DONE,
                    d->pending_trigger_sample_sequence,
                    d->pending_trigger_sensor_id);
        return;
    }

    latch_event(d, config, now_timestamp_ns, event_type, axis_id);
    trace_event(d, ROBOT_MOTION_TRACE_CLASSIFICATION_DONE,
                result->trigger_sample_sequence,
                result->trigger_sensor_id);
    d->diagnostic.rearm_block_mask = 0U;
    for (i = 0U; i < 3U; i++)
    {
        if (abs_f(d->latest_linear_residual[i]) >
            config->axis_rearm_mps2[i])
            d->diagnostic.rearm_block_mask |= (uint8_t)(1U << i);
    }
    if (d->tilt_active != 0U)
        d->diagnostic.rearm_block_mask |= ROBOT_MOTION_DIAG_BLOCK_TILT;
    if (now_timestamp_ns < d->cooldown_until_ns)
        d->diagnostic.rearm_block_mask |= ROBOT_MOTION_DIAG_BLOCK_COOLDOWN;
    (void)best_score;
}

void RobotMotionDetectorV2_ProcessBatchWithTrace(RobotMotionDetectorV2 *d,
                                        const RobotMotionConfig *config,
                                        const RobotMotionImuBatch *batch,
                                        RobotMotionDetectorV2Result *result,
                                        RobotMotionDetectorV2TraceFn trace_fn,
                                        void *trace_context)
{
    uint16_t i;
    uint8_t has_direct_linear = 0U;

    if ((d == NULL) || (config == NULL) || (batch == NULL) || (result == NULL))
        return;
    (void)memset(result, 0, sizeof(*result));
    d->trace_fn = trace_fn;
    d->trace_context = trace_context;
    d->trace_message_id = batch->message_id;

    /* Select the direct Android linear-acceleration stream for the whole batch. */
    for (i = 0U; i < batch->record_count; i++)
    {
        const RobotMotionImuRecord *r = &batch->records[i];
        if ((r->sensor_id == ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION) &&
            (r->value_count >= 3U) && (r->has_nonfinite_value == 0U))
            has_direct_linear = 1U;
    }
    if ((has_direct_linear != 0U) && (d->direct_linear_acceleration_seen == 0U))
    {
        d->direct_linear_acceleration_seen = 1U;
        d->history_count = 0U;
        d->history_next = 0U;
        d->baseline_ready = 0U;
        clear_event_windows(d);
        clear_candidates(d);
    }

    for (i = 0U; i < batch->record_count; i++)
    {
        const RobotMotionImuRecord *r = &batch->records[i];

        if (r->has_nonfinite_value != 0U)
        {
            if ((r->sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED) ||
                (r->sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER) ||
                (r->sensor_id == ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION))
            {
                d->diagnostic.last_accel_sample_sequence = r->sample_sequence;
                d->last_accel_valid = 0U;
            }
            else if (r->sensor_id == ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR)
            {
                d->diagnostic.last_rotation_sample_sequence = r->sample_sequence;
                d->last_rotation_valid = 0U;
            }
            else if ((r->sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED) ||
                     (r->sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE))
            {
                d->gyro_previous_valid = 0U;
            }
            result->records_rejected++;
            continue;
        }

        if ((r->sensor_id == ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION) ||
            (r->sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED) ||
            (r->sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER))
        {
            if (r->value_count < 3U)
            {
                result->records_rejected++;
                continue;
            }

            trace_event(d, ROBOT_MOTION_TRACE_SAMPLE_INGRESS, r->sample_sequence, r->sensor_id);
            result->records_used++;
            if (r->sensor_id == ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION)
            {
                process_linear_vector(d, config, r, r->values,
                                      ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION);
            }
            else if (d->direct_linear_acceleration_seen == 0U)
            {
                process_raw_accelerometer(d, config, r);
            }
        }
        else if ((r->sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED) ||
                 (r->sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE))
        {
            if (r->value_count < 3U)
            {
                d->gyro_previous_valid = 0U;
                result->records_rejected++;
                continue;
            }
            trace_event(d, ROBOT_MOTION_TRACE_SAMPLE_INGRESS, r->sample_sequence, r->sensor_id);
            result->records_used++;
            process_gyroscope(d, config, r);
        }
        else if (r->sensor_id == ROBOT_MOTION_SENSOR_GRAVITY)
        {
            if (r->value_count < 3U)
            {
                result->records_rejected++;
                continue;
            }
            /* TYPE_GRAVITY is accepted for accounting only. Raw mode uses
             * the fixed startup reference instead of a moving gravity vector. */
            trace_event(d, ROBOT_MOTION_TRACE_SAMPLE_INGRESS, r->sample_sequence, r->sensor_id);
            result->records_used++;
        }
        else if (r->sensor_id == ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR)
        {
            if (r->value_count < 4U)
            {
                d->diagnostic.last_rotation_sample_sequence = r->sample_sequence;
                d->last_rotation_valid = 0U;
                result->records_rejected++;
                continue;
            }
            trace_event(d, ROBOT_MOTION_TRACE_SAMPLE_INGRESS, r->sample_sequence, r->sensor_id);
            result->records_used++;
            process_rotation_vector(d, config, r);
        }
        else
        {
            result->records_rejected++;
            continue;
        }

        if (result->event_type == ROBOT_MOTION_V2_EVENT_NONE)
            classify_pending_event(d, config, r->event_timestamp_ns, result);
    }

    result->records_rejected = (uint16_t)(batch->record_count -
                                          result->records_used);
    d->trace_fn = NULL;
    d->trace_context = NULL;
    d->trace_message_id = 0U;
}

void RobotMotionDetectorV2_ProcessBatch(RobotMotionDetectorV2 *d,
                                        const RobotMotionConfig *config,
                                        const RobotMotionImuBatch *batch,
                                        RobotMotionDetectorV2Result *result)
{
    RobotMotionDetectorV2_ProcessBatchWithTrace(d, config, batch, result,
                                                NULL, NULL);
}
