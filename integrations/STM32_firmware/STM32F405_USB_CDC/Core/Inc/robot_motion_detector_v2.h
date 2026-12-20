#ifndef ROBOT_MOTION_DETECTOR_V2_H
#define ROBOT_MOTION_DETECTOR_V2_H

#include <stdint.h>
#include "robot_motion_config_v1.h"
#include "robot_motion_result_v2.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_MOTION_DETECTOR_HISTORY_MAX 64U
#define ROBOT_MOTION_DETECTOR_EVENT_WINDOW 5U
#define ROBOT_MOTION_DETECTOR_GRAVITY_MAX_AGE_NS 50000000ULL
#define ROBOT_MOTION_DETECTOR_WINDOW_TIMEOUT_NS 200000000ULL

typedef void (*RobotMotionDetectorV2TraceFn)(void *context,
                                             uint16_t event_code,
                                             uint32_t message_id,
                                             uint32_t sample_sequence,
                                             uint16_t sensor_id);

#define ROBOT_MOTION_TRACE_SAMPLE_INGRESS       1U
#define ROBOT_MOTION_TRACE_TRIGGER_MARKED       2U
#define ROBOT_MOTION_TRACE_WINDOW_READY         3U
#define ROBOT_MOTION_TRACE_CLASSIFICATION_DONE  4U

typedef struct
{
    float values[3];
    uint32_t sample_sequence;
    uint64_t timestamp_ns;
} RobotMotionDetectorV2VectorSample;

typedef struct
{
    float quaternion[4];
    uint32_t sample_sequence;
    uint64_t timestamp_ns;
} RobotMotionDetectorV2RotationSample;

typedef struct
{
    /* Idle-only bias baseline for linear acceleration (or legacy fallback). */
    float accel_history[ROBOT_MOTION_DETECTOR_HISTORY_MAX][3];
    uint8_t history_count;
    uint8_t history_next;

    /* Rolling pre-trigger windows. All XYZ components share one timestamp. */
    RobotMotionDetectorV2VectorSample linear_window[ROBOT_MOTION_DETECTOR_EVENT_WINDOW];
    uint8_t linear_window_count;
    uint8_t linear_window_next;
    RobotMotionDetectorV2RotationSample rotation_window[ROBOT_MOTION_DETECTOR_EVENT_WINDOW];
    uint8_t rotation_window_count;
    uint8_t rotation_window_next;

    /* Fixed sensor-frame gravity vector captured once from stationary startup samples. */
    float gravity_reference[3];
    float gravity_reference_sum[3];
    uint16_t gravity_reference_count;
    uint8_t gravity_reference_valid;
    /* Release policy for a positive-Z lift signature (laboratory policy). */
    uint16_t latched_event_type;
    uint8_t latched_axis_id;
    uint8_t latched_requires_negative_z;
    uint8_t latched_negative_z_seen;
    uint8_t direct_linear_acceleration_seen;

    uint8_t detector_latched;
    uint16_t rearm_count;
    uint64_t cooldown_until_ns;

    uint8_t axis_trigger_count[3];
    uint8_t impact_trigger_count;
    uint8_t tilt_trigger_count[3];

    float reference_quaternion[4];
    uint8_t reference_quaternion_valid;
    /* Gravity direction in sensor coordinates, independent of yaw. */
    float reference_gravity_direction[3];
    uint8_t reference_gravity_direction_valid;
    /* Gyro-propagated gravity direction, periodically corrected by rotation vector. */
    float gyro_gravity_direction[3];
    uint8_t gyro_gravity_direction_valid;
    uint8_t tilt_active; /* Combined gravity-direction quaternion and gyro state. */
    uint8_t rotation_tilt_active;
    uint8_t gyro_tilt_active;
    uint8_t gyro_trigger_count;
    uint8_t gyro_previous_valid;
    uint64_t gyro_previous_timestamp_ns;
    float gyro_previous_rate[3];
    float gyro_tilt_axis_metric[3];
    float tilt_axis_metric[3];

    /* A threshold crossing starts classification; it does not latch the event. */
    uint8_t event_pending;
    uint8_t pending_candidate_mask;
    uint8_t pending_tilt;
    uint8_t pending_linear_samples;
    uint8_t pending_rotation_samples;
    uint8_t pending_window_ready_logged; /* Diagnostic one-shot marker only. */
    uint16_t pending_trigger_sensor_id;
    uint32_t pending_trigger_sample_sequence;
    uint64_t pending_trigger_timestamp_ns;

    float latest_linear_residual[3];
    uint8_t latest_linear_valid;

    /* Read-only instrumentation; these fields never drive detector decisions. */
    RobotMotionDetectorV2Diagnostic diagnostic;
    uint8_t baseline_ready;
    uint8_t last_accel_valid;
    uint8_t last_rotation_valid;

    /* Diagnostic-only callback context, active only during ProcessBatch. */
    RobotMotionDetectorV2TraceFn trace_fn;
    void *trace_context;
    uint32_t trace_message_id;
} RobotMotionDetectorV2;

typedef struct
{
    uint16_t event_type;
    uint8_t axis_id;
    uint16_t trigger_sensor_id;
    uint32_t trigger_sample_sequence;
    uint64_t trigger_event_timestamp_ns;
    uint16_t records_used;
    uint16_t records_rejected;
} RobotMotionDetectorV2Result;

void RobotMotionDetectorV2_Init(RobotMotionDetectorV2 *detector);
void RobotMotionDetectorV2_Reset(RobotMotionDetectorV2 *detector);
void RobotMotionDetectorV2_GetDiagnostic(
                                        const RobotMotionDetectorV2 *detector,
                                        uint64_t now_timestamp_ns,
                                        RobotMotionDetectorV2Diagnostic *out);
void RobotMotionDetectorV2_ProcessBatch(RobotMotionDetectorV2 *detector,
                                        const RobotMotionConfig *config,
                                        const RobotMotionImuBatch *batch,
                                        RobotMotionDetectorV2Result *result);
void RobotMotionDetectorV2_ProcessBatchWithTrace(
                                        RobotMotionDetectorV2 *detector,
                                        const RobotMotionConfig *config,
                                        const RobotMotionImuBatch *batch,
                                        RobotMotionDetectorV2Result *result,
                                        RobotMotionDetectorV2TraceFn trace_fn,
                                        void *trace_context);

#ifdef __cplusplus
}
#endif
#endif
