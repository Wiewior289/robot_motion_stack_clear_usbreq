#ifndef ROBOT_MOTION_RESULT_V2_H
#define ROBOT_MOTION_RESULT_V2_H

#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_MOTION_TYPE_MOTION_RESULT_V2 0x32U
#define ROBOT_MOTION_RESULT_V2_BODY_SIZE 44U
#define ROBOT_MOTION_RESULT_V2_WIRE_SIZE (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_RESULT_V2_BODY_SIZE)
#define ROBOT_MOTION_TYPE_MOTION_RESULT_V2_DIAGNOSTIC 0x33U
#define ROBOT_MOTION_V2_DIAGNOSTIC_EXTENSION_SIZE 48U
#define ROBOT_MOTION_V2_DIAGNOSTIC_BODY_SIZE (ROBOT_MOTION_RESULT_V2_BODY_SIZE + ROBOT_MOTION_V2_DIAGNOSTIC_EXTENSION_SIZE)
#define ROBOT_MOTION_V2_DIAGNOSTIC_WIRE_SIZE (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_V2_DIAGNOSTIC_BODY_SIZE)

#define ROBOT_MOTION_DIAG_STATE_LATCHED         0x01U
#define ROBOT_MOTION_DIAG_STATE_TILT_ACTIVE     0x02U
#define ROBOT_MOTION_DIAG_STATE_REFERENCE_VALID 0x04U
#define ROBOT_MOTION_DIAG_STATE_BASELINE_READY  0x08U
#define ROBOT_MOTION_DIAG_STATE_ROTATION_VALID  0x10U
#define ROBOT_MOTION_DIAG_STATE_COOLDOWN_ACTIVE 0x20U
#define ROBOT_MOTION_DIAG_STATE_ACCEL_VALID     0x40U
#define ROBOT_MOTION_DIAG_STATE_GRAVITY_REFERENCE_VALID 0x80U

#define ROBOT_MOTION_DIAG_BLOCK_AXIS_X   0x01U
#define ROBOT_MOTION_DIAG_BLOCK_AXIS_Y   0x02U
#define ROBOT_MOTION_DIAG_BLOCK_AXIS_Z   0x04U
#define ROBOT_MOTION_DIAG_BLOCK_IMPACT   0x08U
#define ROBOT_MOTION_DIAG_BLOCK_TILT     0x10U
#define ROBOT_MOTION_DIAG_BLOCK_COOLDOWN 0x20U
#define ROBOT_MOTION_DIAG_BLOCK_RELEASE_DIRECTION 0x40U

#define ROBOT_MOTION_DIAG_CANDIDATE_IMPACT 0x08U
#define ROBOT_MOTION_DETECTOR_ADAPTIVE_V2 0x0002U

#define ROBOT_MOTION_V2_EVENT_NONE 0x0000U
#define ROBOT_MOTION_V2_EVENT_IMPACT 0x0001U
#define ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION 0x0002U
#define ROBOT_MOTION_V2_EVENT_TILT 0x0003U

#define ROBOT_MOTION_V2_AXIS_NONE 0U
#define ROBOT_MOTION_V2_AXIS_X 1U
#define ROBOT_MOTION_V2_AXIS_Y 2U
#define ROBOT_MOTION_V2_AXIS_Z 3U
/* AXIS_ID 4..6 encode negative X/Y/Z; 1..3 encode positive X/Y/Z. */
#define ROBOT_MOTION_V2_AXIS_X_NEGATIVE 4U
#define ROBOT_MOTION_V2_AXIS_Y_NEGATIVE 5U
#define ROBOT_MOTION_V2_AXIS_Z_NEGATIVE 6U
#define ROBOT_MOTION_V2_AXIS_MAX 6U

#define ROBOT_MOTION_V2_LED_NONE 0U
#define ROBOT_MOTION_V2_LED_SINGLE 1U
#define ROBOT_MOTION_V2_LED_DOUBLE 2U
#define ROBOT_MOTION_V2_LED_TRIPLE 3U

typedef struct
{
    uint32_t in_reply_to_message_id;
    uint32_t event_id;
    uint16_t detector_id;
    uint16_t event_type;
    uint16_t trigger_sensor_id;
    uint16_t result_flags;
    uint32_t trigger_sample_sequence;
    uint64_t trigger_event_timestamp_ns;
    uint32_t analysis_duration_us;
    uint16_t records_received;
    uint16_t records_used;
    uint16_t records_rejected;
    uint8_t led_action;
    uint8_t axis_id;
    uint32_t config_id;
} RobotMotionResultV2;

typedef struct
{
    uint32_t last_accel_sample_sequence;
    uint32_t last_rotation_sample_sequence;
    float baseline[3];
    float residual[3];
    float tilt_reference_dot_abs;
    uint16_t rearm_count;
    uint16_t cooldown_remaining_ms;
    uint8_t axis_trigger_count[3];
    uint8_t impact_trigger_count;
    uint8_t state_flags;
    uint8_t rearm_block_mask;
    uint8_t candidate_mask;
    uint8_t history_count;
} RobotMotionDetectorV2Diagnostic;

RobotMotionStatus RobotMotionV2_EncodeResult(uint32_t message_id,
                                             const RobotMotionResultV2 *result,
                                             uint8_t *out_data,
                                             size_t out_capacity,
                                             size_t *out_length);

RobotMotionStatus RobotMotionV2_EncodeDiagnosticResult(
                                             uint32_t message_id,
                                             const RobotMotionResultV2 *result,
                                             const RobotMotionDetectorV2Diagnostic *diagnostic,
                                             uint8_t *out_data,
                                             size_t out_capacity,
                                             size_t *out_length);

#ifdef __cplusplus
}
#endif
#endif
