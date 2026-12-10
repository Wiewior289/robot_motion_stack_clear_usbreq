#include "robot_motion_result_v2.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_axis_event_encode(void)
{
    RobotMotionResultV2 result;
    uint8_t payload[ROBOT_MOTION_RESULT_V2_WIRE_SIZE];
    size_t length = 0U;

    (void)memset(&result, 0, sizeof(result));
    result.in_reply_to_message_id = 0x10203040U;
    result.event_id = 7U;
    result.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
    result.config_id = 12U;
    result.event_type = ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION;
    result.trigger_sensor_id = ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED;
    result.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID |
                          ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED;
    result.trigger_sample_sequence = 123U;
    result.trigger_event_timestamp_ns = 9876543210ULL;
    result.analysis_duration_us = 8U;
    result.records_received = 8U;
    result.records_used = 2U;
    result.records_rejected = 6U;
    result.led_action = ROBOT_MOTION_V2_LED_SINGLE;
    result.axis_id = ROBOT_MOTION_V2_AXIS_X;

    assert(RobotMotionV2_EncodeResult(55U, &result, payload,
                                      sizeof(payload), &length) ==
           ROBOT_MOTION_STATUS_OK);
    assert(length == ROBOT_MOTION_RESULT_V2_WIRE_SIZE);
    assert(payload[0] == ROBOT_MOTION_SCHEMA_VERSION);
    assert(payload[1] == ROBOT_MOTION_TYPE_MOTION_RESULT_V2);
    assert(payload[12U + 39U] == ROBOT_MOTION_V2_AXIS_X);
    assert(payload[12U + 40U] == 12U);
}

static void test_reject_axis_without_axis_id(void)
{
    RobotMotionResultV2 result;
    uint8_t payload[ROBOT_MOTION_RESULT_V2_WIRE_SIZE];
    size_t length = 0U;

    (void)memset(&result, 0, sizeof(result));
    result.event_id = 1U;
    result.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
    result.config_id = 12U;
    result.event_type = ROBOT_MOTION_V2_EVENT_TILT;
    result.trigger_sensor_id = ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR;
    result.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID;
    result.trigger_event_timestamp_ns = 1U;
    result.records_received = 1U;
    result.records_used = 1U;
    result.axis_id = ROBOT_MOTION_V2_AXIS_NONE;

    assert(RobotMotionV2_EncodeResult(1U, &result, payload,
                                      sizeof(payload), &length) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);
}

static void test_diagnostic_result_keeps_v2_prefix(void)
{
    RobotMotionResultV2 result;
    RobotMotionDetectorV2Diagnostic d;
    uint8_t payload[ROBOT_MOTION_V2_DIAGNOSTIC_WIRE_SIZE];
    size_t length = 0U;
    (void)memset(&result, 0, sizeof(result));
    result.in_reply_to_message_id = 0x10203040U;
    result.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
    result.config_id = 9U;
    result.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID;
    result.records_received = 12U;
    result.records_used = 8U;
    result.records_rejected = 4U;
    (void)memset(&d, 0, sizeof(d));
    d.last_accel_sample_sequence = 123U;
    d.last_rotation_sample_sequence = 456U;
    d.baseline[0] = 1.0f; d.baseline[1] = 2.0f; d.baseline[2] = 3.0f;
    d.residual[0] = 0.25f; d.residual[1] = -0.5f; d.residual[2] = 0.75f;
    d.tilt_reference_dot_abs = 0.8660254f;
    d.rearm_count = 7U;
    d.cooldown_remaining_ms = 125U;
    d.axis_trigger_count[0] = 1U; d.axis_trigger_count[1] = 2U; d.axis_trigger_count[2] = 3U;
    d.impact_trigger_count = 4U;
    d.state_flags = ROBOT_MOTION_DIAG_STATE_LATCHED |
                    ROBOT_MOTION_DIAG_STATE_BASELINE_READY |
                    ROBOT_MOTION_DIAG_STATE_COOLDOWN_ACTIVE |
                    ROBOT_MOTION_DIAG_STATE_GRAVITY_REFERENCE_VALID;
    d.rearm_block_mask = ROBOT_MOTION_DIAG_BLOCK_AXIS_Y |
                         ROBOT_MOTION_DIAG_BLOCK_COOLDOWN |
                         ROBOT_MOTION_DIAG_BLOCK_RELEASE_DIRECTION;
    d.candidate_mask = 0x02U;
    d.history_count = 10U;
    assert(RobotMotionV2_EncodeDiagnosticResult(77U, &result, &d, payload,
           sizeof(payload), &length) == ROBOT_MOTION_STATUS_OK);
    assert(length == ROBOT_MOTION_V2_DIAGNOSTIC_WIRE_SIZE);
    assert(payload[1U] == ROBOT_MOTION_TYPE_MOTION_RESULT_V2_DIAGNOSTIC);
    assert(payload[4U] == (uint8_t)ROBOT_MOTION_V2_DIAGNOSTIC_BODY_SIZE);
    assert(payload[56U] == 123U);
    assert(payload[60U] == 0xC8U && payload[61U] == 0x01U);
    assert(payload[100U] == d.state_flags);
    assert(payload[101U] == d.rearm_block_mask);
    assert(payload[102U] == d.candidate_mask && payload[103U] == d.history_count);
}

static void test_impact_uses_no_axis(void)
{
    RobotMotionResultV2 result;
    uint8_t payload[ROBOT_MOTION_RESULT_V2_WIRE_SIZE];
    size_t length = 0U;

    (void)memset(&result, 0, sizeof(result));
    result.event_id = 2U;
    result.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
    result.config_id = 12U;
    result.event_type = ROBOT_MOTION_V2_EVENT_IMPACT;
    result.trigger_sensor_id = ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED;
    result.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID;
    result.trigger_event_timestamp_ns = 2U;
    result.records_received = 1U;
    result.records_used = 1U;
    result.axis_id = ROBOT_MOTION_V2_AXIS_NONE;

    assert(RobotMotionV2_EncodeResult(2U, &result, payload,
                                      sizeof(payload), &length) ==
           ROBOT_MOTION_STATUS_OK);
}


static void test_negative_axis_id_and_led_family(void)
{
    RobotMotionResultV2 result;
    uint8_t payload[ROBOT_MOTION_RESULT_V2_WIRE_SIZE];
    size_t length = 0U;

    (void)memset(&result, 0, sizeof(result));
    result.event_id = 8U;
    result.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
    result.config_id = 12U;
    result.event_type = ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION;
    result.trigger_sensor_id = ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED;
    result.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID |
                          ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED;
    result.trigger_event_timestamp_ns = 2U;
    result.records_received = 1U;
    result.records_used = 1U;
    result.led_action = ROBOT_MOTION_V2_LED_DOUBLE;
    result.axis_id = ROBOT_MOTION_V2_AXIS_Y_NEGATIVE;

    assert(RobotMotionV2_EncodeResult(2U, &result, payload,
                                      sizeof(payload), &length) ==
           ROBOT_MOTION_STATUS_OK);
    assert(payload[12U + 39U] == ROBOT_MOTION_V2_AXIS_Y_NEGATIVE);
}

static void test_impact_can_report_signed_dominant_axis(void)
{
    RobotMotionResultV2 result;
    uint8_t payload[ROBOT_MOTION_RESULT_V2_WIRE_SIZE];
    size_t length = 0U;

    (void)memset(&result, 0, sizeof(result));
    result.event_id = 3U;
    result.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
    result.config_id = 12U;
    result.event_type = ROBOT_MOTION_V2_EVENT_IMPACT;
    result.trigger_sensor_id = ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED;
    result.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID;
    result.trigger_event_timestamp_ns = 3U;
    result.records_received = 1U;
    result.records_used = 1U;
    result.axis_id = ROBOT_MOTION_V2_AXIS_Z_NEGATIVE;

    assert(RobotMotionV2_EncodeResult(3U, &result, payload,
                                      sizeof(payload), &length) ==
           ROBOT_MOTION_STATUS_OK);
}

int main(void)
{
    test_axis_event_encode();
    test_reject_axis_without_axis_id();
    test_impact_uses_no_axis();
    test_negative_axis_id_and_led_family();
    test_impact_can_report_signed_dominant_axis();
    test_diagnostic_result_keeps_v2_prefix();
    puts("ROBOT MOTION RESULT V2 tests: PASS");
    return 0;
}
