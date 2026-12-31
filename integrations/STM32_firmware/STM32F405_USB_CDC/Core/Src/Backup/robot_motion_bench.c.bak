#include "robot_motion_bench.h"
#include "robot_motion_result_v2.h"
#include "robot_control_dispatcher.h"
#include "robot_application_router.h"
#include "robot_service_timing_link_v1.h"
#include "robot_motion_diagnostic_v1.h"
#include "robot_traction_startup_duty_v1.h"

#include <string.h>



static void bench_put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void bench_put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint16_t bench_get_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t bench_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint8_t event_led_action_v1(uint16_t event_type)
{
    if (event_type == ROBOT_MOTION_EVENT_IMPACT) return ROBOT_MOTION_LED_SINGLE_PULSE;
    if (event_type == ROBOT_MOTION_EVENT_LIFT_Z) return ROBOT_MOTION_LED_DOUBLE_PULSE;
    return ROBOT_MOTION_LED_NONE;
}

static uint8_t event_led_action_v2(uint16_t event_type, uint8_t axis_id)
{
    uint8_t axis = (axis_id > ROBOT_MOTION_V2_AXIS_Z) ?
                   (uint8_t)(axis_id - 3U) : axis_id;
    if (event_type == ROBOT_MOTION_V2_EVENT_IMPACT) return ROBOT_MOTION_V2_LED_SINGLE;
    if ((event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION) ||
        (event_type == ROBOT_MOTION_V2_EVENT_TILT))
    {
        if (axis == ROBOT_MOTION_V2_AXIS_X) return ROBOT_MOTION_V2_LED_SINGLE;
        if (axis == ROBOT_MOTION_V2_AXIS_Y) return ROBOT_MOTION_V2_LED_DOUBLE;
        if (axis == ROBOT_MOTION_V2_AXIS_Z) return ROBOT_MOTION_V2_LED_TRIPLE;
    }
    return ROBOT_MOTION_V2_LED_NONE;
}

static uint8_t is_accelerometer(uint16_t sensor_id)
{
    return ((sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED) ||
            (sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER)) ? 1U : 0U;
}

static uint8_t detect_batch(RobotMotionBench *bench,
                            const RobotMotionImuBatch *batch,
                            uint32_t duration_us,
                            RobotMotionResult *result)
{
    uint16_t i;
    uint8_t event_found = 0U;
    const RobotMotionImuRecord *trigger = NULL;

    (void)memset(result, 0, sizeof(*result));
    result->in_reply_to_message_id = batch->message_id;
    result->detector_id = ROBOT_MOTION_DETECTOR_BENCH_THRESHOLD_V1;
    result->event_type = ROBOT_MOTION_EVENT_NONE;
    result->analysis_duration_us = duration_us;
    result->records_received = batch->record_count;

    for (i = 0U; i < batch->record_count; i++)
    {
        const RobotMotionImuRecord *record = &batch->records[i];
        float x;
        float y;
        float z;
        float magnitude_squared;
        int8_t direction = 0;

        if ((is_accelerometer(record->sensor_id) == 0U) ||
            (record->has_nonfinite_value != 0U) ||
            (record->value_count < 3U))
        {
            result->records_rejected++;
            continue;
        }

        x = record->values[0];
        y = record->values[1];
        z = record->values[2];
        magnitude_squared = (x * x) + (y * y) + (z * z);
        result->records_used++;

        if ((magnitude_squared >=
             (ROBOT_MOTION_BENCH_IMPACT_MAGNITUDE_MPS2 *
              ROBOT_MOTION_BENCH_IMPACT_MAGNITUDE_MPS2)) &&
            (bench->impact_latched == 0U) &&
            (record->event_timestamp_ns != 0U))
        {
            result->event_type = ROBOT_MOTION_EVENT_IMPACT;
            trigger = record;
            event_found = 1U;
        }

        if (magnitude_squared <=
            (ROBOT_MOTION_BENCH_IMPACT_REARM_MPS2 *
             ROBOT_MOTION_BENCH_IMPACT_REARM_MPS2))
        {
            bench->impact_latched = 0U;
        }
        else if (event_found != 0U)
        {
            bench->impact_latched = 1U;
        }

        if (z >= ROBOT_MOTION_BENCH_LIFT_Z_THRESHOLD_MPS2)
            direction = 1;
        else if (z <= -ROBOT_MOTION_BENCH_LIFT_Z_THRESHOLD_MPS2)
            direction = -1;

        if (direction == 0)
        {
            if (z < ROBOT_MOTION_BENCH_LIFT_Z_REARM_MPS2 &&
                z > -ROBOT_MOTION_BENCH_LIFT_Z_REARM_MPS2)
            {
                bench->lift_since_ns = 0U;
                bench->lift_direction = 0;
                bench->lift_latched = 0U;
            }
        }
        else if (bench->lift_latched == 0U)
        {
            if ((bench->lift_direction != direction) ||
                (bench->lift_since_ns == 0U))
            {
                bench->lift_direction = direction;
                bench->lift_since_ns = record->event_timestamp_ns;
            }
            else if ((event_found == 0U) &&
                     (record->event_timestamp_ns >= bench->lift_since_ns) &&
                     ((record->event_timestamp_ns - bench->lift_since_ns) >=
                      ROBOT_MOTION_BENCH_LIFT_PERSISTENCE_NS) &&
                     (record->event_timestamp_ns != 0U))
            {
                result->event_type = ROBOT_MOTION_EVENT_LIFT_Z;
                trigger = record;
                event_found = 1U;
                bench->lift_latched = 1U;
            }
        }
    }

    result->records_rejected = (uint16_t)(result->records_received -
                                          result->records_used);
    result->result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID;

    if (event_found != 0U)
    {
        if (trigger != NULL)
        {
            result->event_id = bench->next_event_id;
            bench->next_event_id++;
            if (bench->next_event_id == 0U)
                bench->next_event_id = 1U;
            result->trigger_sensor_id = trigger->sensor_id;
            result->trigger_sample_sequence = trigger->sample_sequence;
            result->trigger_event_timestamp_ns = trigger->event_timestamp_ns;
            bench->detector_events++;
        }
        else
        {
            result->event_type = ROBOT_MOTION_EVENT_NONE;
        }
    }

    return 1U;
}

/*
 * The current CubeMX map and connector wiring do not yet provide four
 * independently verified MOSFET channels. Keep every logical actuator
 * unavailable until a platform adapter with a commissioned pin map replaces
 * these default callbacks.
 */
static uint8_t BenchPeripheral_IsAvailable(void *context, uint8_t actuator_id)
{
    (void)context;
    (void)actuator_id;
    return 0U;
}

static uint8_t BenchPeripheral_InterlocksOk(void *context, uint8_t actuator_id)
{
    (void)context;
    (void)actuator_id;
    return 0U;
}

static RobotPeripheralResult BenchPeripheral_SetOutput(
    void *context, uint8_t actuator_id, uint8_t state)
{
    (void)context;
    (void)actuator_id;
    (void)state;
    return ROBOT_PERIPHERAL_BAD_STATE;
}

static uint8_t BenchPeripheral_ReadOutput(
    void *context, uint8_t actuator_id, uint8_t *out_state)
{
    (void)context;
    (void)actuator_id;
    if (out_state != NULL)
        *out_state = ROBOT_CONTROL_ACTUATOR_UNKNOWN;
    return 0U;
}

static const RobotPeripheralOps bench_peripheral_ops = {
    BenchPeripheral_IsAvailable,
    BenchPeripheral_InterlocksOk,
    BenchPeripheral_SetOutput,
    BenchPeripheral_ReadOutput
};

void RobotMotionBench_Init(RobotMotionBench *bench)
{
    if (bench == NULL)
        return;
    (void)memset(bench, 0, sizeof(*bench));
    bench->next_message_id = 1U;
    bench->next_event_id = 1U;
    RobotMotionConfig_Defaults(&bench->config);
    RobotMotionDetectorV2_Init(&bench->adaptive_detector);
    RobotMotionDiagnosticRing_Init(&bench->diagnostic_ring);
    RobotControlDispatcher_Init(&bench->control_dispatcher);
    (void)RobotPeripheralController_Init(
        &bench->peripheral_controller,
        &bench_peripheral_ops,
        NULL,
        ROBOT_MOTION_BENCH_PERIPHERAL_MAX_LEASE_US);
}

uint8_t RobotMotionBench_DiagnosticPush(RobotMotionBench *bench,
    uint32_t timestamp_us, uint16_t event_code, uint8_t source_id, uint8_t event_flags,
    uint32_t command_id, int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3)
{
    if (bench == NULL) return 0U;
    if (event_code == ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT)
        return RobotMotionDiagnosticRing_PushCritical(&bench->diagnostic_ring,
            timestamp_us, event_code, source_id, event_flags, command_id,
            arg0, arg1, arg2, arg3);
    return RobotMotionDiagnosticRing_Push(&bench->diagnostic_ring, timestamp_us,
        event_code, source_id, event_flags, command_id, arg0, arg1, arg2, arg3);
}

void RobotMotionBench_SetServiceTimingProbe(RobotMotionBench *bench,
                                            RobotServiceTimingProbe *probe)
{
    if (bench != NULL)
        bench->service_timing_probe = probe;
}

void RobotMotionBench_SetControlHandler(RobotMotionBench *bench,
                                        RobotMotionBenchControlFn control_fn,
                                        void *control_context)
{
    if (bench != NULL)
    {
        bench->control_fn = control_fn;
        bench->control_context = control_context;
    }
}

void RobotMotionBench_SetStartupDutyHandler(
    RobotMotionBench *bench, RobotMotionBenchStartupDutyFn startup_duty_fn,
    void *startup_duty_context)
{
    if (bench != NULL)
    {
        bench->startup_duty_fn = startup_duty_fn;
        bench->startup_duty_context = startup_duty_context;
    }
}

uint8_t RobotMotionBench_ApplyPendingServiceTimingReset(RobotMotionBench *bench)
{
    if ((bench == NULL) || (bench->service_timing_reset_pending == 0U))
        return 0U;
    if ((bench->service_timing_probe == NULL) ||
        (RobotServiceTimingProbe_Reset(bench->service_timing_probe) == 0U))
        return 0U;
    bench->service_timing_reset_pending = 0U;
    return 1U;
}

uint8_t RobotMotionBench_Accept(RobotMotionBench *bench,
                                const CzarRequest *request,
                                uint32_t rx_timestamp_us)
{
    if ((bench == NULL) || (request == NULL))
        return 0U;
    if (bench->occupied != 0U)
    {
        bench->rejected_busy_requests++;
        return 0U;
    }

    /*
     * A new CZAR session denotes a new USB application connection. Temporary
     * tuning parameters must not leak into the next test session.
     */
    if ((bench->config_session_id != 0U) &&
        (bench->config_session_id != request->session_id))
    {
        (void)RobotMotionDiagnosticRing_Push(&bench->diagnostic_ring, rx_timestamp_us,
            ROBOT_MOTION_DIAG_EVENT_SESSION_CHANGE, ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP,
            2U, 0U, (int32_t)bench->config_session_id, (int32_t)request->session_id,
            bench->control_dispatcher.motion_state, 0xFFFFFFFFUL);
        RobotMotionConfig_Defaults(&bench->config);
        RobotControlDispatcher_ResetSession(&bench->control_dispatcher,
                                            request->session_id);
        RobotPeripheralController_ResetSession(&bench->peripheral_controller);
        bench->config_updates = 0U;
        bench->config_rejections = 0U;
        bench->config_active = 0U;
        RobotMotionDetectorV2_Reset(&bench->adaptive_detector);
        bench->impact_latched = 0U;
        bench->lift_latched = 0U;
        bench->lift_since_ns = 0U;
        bench->lift_direction = 0;
    }
    bench->config_session_id = request->session_id;
    if ((request->payload_len > CZAR_MAX_PAYLOAD_SIZE) ||
        ((request->status == CZAR_STATUS_OK) &&
         ((request->payload == NULL) || (request->payload_len == 0U))))
        return 0U;

    bench->request = *request;
    bench->request.payload = NULL;
    bench->request_payload_len = 0U;
    if ((request->status == CZAR_STATUS_OK) && (request->payload_len > 0U))
    {
        (void)memcpy(bench->request_payload, request->payload, request->payload_len);
        bench->request.payload = bench->request_payload;
        bench->request_payload_len = request->payload_len;
    }
    bench->rx_timestamp_us = rx_timestamp_us;
    bench->response_payload_len = 0U;
    bench->occupied = 1U;
    bench->processed = 0U;
    bench->accepted_requests++;
    return 1U;
}

uint8_t RobotMotionBench_ProcessWithTrace(RobotMotionBench *bench,
                                 RobotMotionBenchClockFn clock_fn,
                                 RobotMotionBenchLedFn led_fn,
                                 void *context,
                                 RobotMotionBenchTraceFn trace_fn,
                                 void *trace_context)
{
    RobotMotionStatus decode_status;
    uint32_t detector_start;
    uint32_t detector_end;
    uint32_t response_message_id;
    size_t encoded_length = 0U;
    RobotApplicationRoute route;

    if ((bench == NULL) || (bench->occupied == 0U) ||
        (bench->processed != 0U) || (clock_fn == NULL))
        return 0U;

    bench->last_detector_batch_message_id = 0U;
    bench->last_detector_trigger_sample_sequence = 0U;
    bench->last_detector_trigger_sensor_id = 0U;

    bench->last_detector_batch_message_id = 0U;
    bench->last_detector_trigger_sample_sequence = 0U;
    bench->last_detector_trigger_sensor_id = 0U;

    if (bench->request.status != CZAR_STATUS_OK)
    {
        bench->response_payload_len = 0U;
        bench->processed = 1U;
        return 1U;
    }

    decode_status = RobotApplicationRouter_Classify(
        bench->request_payload, bench->request_payload_len, &route);
    if (decode_status != ROBOT_MOTION_STATUS_OK)
    {
        if (decode_status == ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE)
        {
            bench->request.status = CZAR_STATUS_UNSUPPORTED_TYPE;
            bench->unsupported_application_types++;
        }
        else
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
        }
        bench->response_payload_len = 0U;
        bench->processed = 1U;
        return 1U;
    }

    if (route == ROBOT_APPLICATION_ROUTE_CONFIG_COMMAND)
    {
        RobotMotionConfigMessage command;
        size_t config_length = 0U;
        decode_status = RobotMotionConfig_DecodeCommand(bench->request_payload,
                                                         bench->request_payload_len,
                                                         &command);
        if (decode_status != ROBOT_MOTION_STATUS_OK)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
            bench->processed = 1U;
            return 1U;
        }
        if (command.status == ROBOT_MOTION_CONFIG_STATUS_OK)
        {
            if (command.command == ROBOT_MOTION_CONFIG_CMD_SET)
            {
                command.config.config_id = bench->config.config_id + 1U;
                if (command.config.config_id == 0U) command.config.config_id = 1U;
                bench->config = command.config;
                bench->config_active = 1U;
                        RobotMotionDetectorV2_Reset(&bench->adaptive_detector);
                bench->config_updates++;
            }
            else if (command.command != ROBOT_MOTION_CONFIG_CMD_GET)
            {
                command.status = ROBOT_MOTION_CONFIG_STATUS_BAD_COMMAND;
            }
        }
        if (command.status != ROBOT_MOTION_CONFIG_STATUS_OK)
            bench->config_rejections++;

        response_message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U) bench->next_message_id = 1U;
        if (RobotMotionConfig_EncodeResponse(response_message_id,
                                             command.command,
                                             command.status,
                                             (command.status == ROBOT_MOTION_CONFIG_STATUS_OK) ?
                                                 &bench->config : NULL,
                                             bench->response_payload,
                                             sizeof(bench->response_payload),
                                             &config_length) != ROBOT_MOTION_STATUS_OK)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->response_payload_len = 0U;
            bench->application_decode_errors++;
        }
        else
        {
            bench->request.status = CZAR_STATUS_OK;
            bench->response_payload_len = (uint16_t)config_length;
        }
        bench->processed = 1U;
        return 1U;
    }

    if (route == ROBOT_APPLICATION_ROUTE_MOTION_DIAGNOSTIC_REQUEST)
    {
        RobotMotionDiagnosticRequest diagnostic_request;
        size_t diagnostic_length = 0U;
        if (RobotMotionDiagnosticV1_DecodeRequest(bench->request_payload,
                bench->request_payload_len, &diagnostic_request) == 0U)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
        }
        else
        {
            response_message_id = bench->next_message_id++;
            if (bench->next_message_id == 0U) bench->next_message_id = 1U;
            if (RobotMotionDiagnosticV1_EncodeResponse(&bench->diagnostic_ring,
                    &diagnostic_request, response_message_id,
                    bench->response_payload, sizeof(bench->response_payload),
                    &diagnostic_length) == 0U)
            {
                bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
                bench->application_decode_errors++;
                bench->response_payload_len = 0U;
            }
            else
            {
                bench->request.status = CZAR_STATUS_OK;
                bench->response_payload_len = (uint16_t)diagnostic_length;
            }
        }
        bench->processed = 1U;
        return 1U;
    }

    if (route == ROBOT_APPLICATION_ROUTE_SERVICE_TIMING_REQUEST)
    {
        RobotServiceTimingRequest timing_request;
        RobotServiceTimingResponse timing_response;

        if ((bench->service_timing_probe == NULL) ||
            (RobotServiceTimingLinkV1_DecodeRequest(
                bench->request_payload, bench->request_payload_len,
                &timing_request) != ROBOT_MOTION_STATUS_OK) ||
            (RobotServiceTimingProbe_GetSnapshot(
                bench->service_timing_probe, &timing_response.snapshot) == 0U))
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
            bench->processed = 1U;
            return 1U;
        }

        response_message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U)
            bench->next_message_id = 1U;
        timing_response.message_id = response_message_id;
        timing_response.in_reply_to_message_id = timing_request.message_id;
        timing_response.operation = timing_request.operation;
        timing_response.result =
            (timing_request.operation == ROBOT_SERVICE_TIMING_OPERATION_RESET) ?
            ROBOT_SERVICE_TIMING_RESULT_RESET_SCHEDULED :
            ROBOT_SERVICE_TIMING_RESULT_OK;

        if (RobotServiceTimingLinkV1_EncodeResponse(
                &timing_response,
                bench->response_payload,
                sizeof(bench->response_payload),
                &encoded_length) != ROBOT_MOTION_STATUS_OK)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->response_payload_len = 0U;
            bench->application_decode_errors++;
        }
        else
        {
            bench->request.status = CZAR_STATUS_OK;
            bench->response_payload_len = (uint16_t)encoded_length;
            if (timing_request.operation == ROBOT_SERVICE_TIMING_OPERATION_RESET)
                bench->service_timing_reset_pending = 1U;
        }
        bench->processed = 1U;
        return 1U;
    }

    if (route == ROBOT_APPLICATION_ROUTE_TRACTION_STARTUP_DUTY_COMMAND)
    {
        RobotTractionStartupDutyV1Command command;
        RobotTractionStartupDutyV1Response response;
        size_t response_length = 0U;
        uint8_t accepted = 0U;
        if (RobotTractionStartupDutyV1_DecodeCommand(
                bench->request_payload, bench->request_payload_len,
                &command) == 0U)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
            bench->processed = 1U;
            return 1U;
        }
        (void)memset(&response, 0, sizeof(response));
        response.message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U) bench->next_message_id = 1U;
        response.in_reply_to_message_id = command.message_id;
        response.request_id = command.request_id;
        response.reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_HANDLER_UNAVAILABLE;
        response.controller_state = 5U;
        response.applied_left_permille = ROBOT_TRACTION_STARTUP_DUTY_V1_DEFAULT_DUTY;
        response.applied_right_permille = ROBOT_TRACTION_STARTUP_DUTY_V1_DEFAULT_DUTY;
        response.fault_flags = 0x80000000UL;
        response.requested_left_permille = command.left_permille;
        response.requested_right_permille = command.right_permille;
        if (bench->startup_duty_fn != NULL)
            accepted = bench->startup_duty_fn(bench->startup_duty_context,
                command.left_permille, command.right_permille,
                bench->rx_timestamp_us, &response);
        response.result = accepted ? ROBOT_TRACTION_STARTUP_DUTY_RESULT_ACCEPTED :
                                     ROBOT_TRACTION_STARTUP_DUTY_RESULT_REJECTED;
        if (accepted) response.reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_NONE;
        else if (response.reason == ROBOT_TRACTION_STARTUP_DUTY_REASON_NONE)
            response.reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_SAFE_STATE;
        if (!RobotTractionStartupDutyV1_EncodeResponse(
                &response, bench->response_payload, sizeof(bench->response_payload),
                &response_length))
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
        }
        else
        {
            bench->request.status = CZAR_STATUS_OK;
            bench->response_payload_len = (uint16_t)response_length;
        }
        bench->processed = 1U;
        return 1U;
    }

    if (route == ROBOT_APPLICATION_ROUTE_BENCH_CONTROL_COMMAND)
    {
        uint32_t request_message_id;
        uint32_t request_id;
        uint8_t operation;
        uint8_t result = 0U;
        uint8_t state = 0U;
        uint8_t reason = 0xFFU;
        uint8_t armed = 0U;
        uint32_t fault_flags = 0x80000000UL;
        uint8_t *out = bench->response_payload;

        if ((bench->request_payload_len != 20U) ||
            (bench_get_u16(bench->request_payload + 4U) != 8U) ||
            (bench->request_payload[17U] != 0U) ||
            (bench->request_payload[18U] != 0U) ||
            (bench->request_payload[19U] != 0U))
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
            bench->processed = 1U;
            return 1U;
        }

        request_message_id = bench_get_u32(bench->request_payload + 8U);
        request_id = bench_get_u32(bench->request_payload + 12U);
        operation = bench->request_payload[16U];

        if ((operation == 1U) || (operation == 2U))
        {
            if (bench->control_fn != NULL)
            {
                result = bench->control_fn(
                    bench->control_context, operation, bench->rx_timestamp_us,
                    &state, &reason, &armed, &fault_flags);
            }
        }
        else
        {
            reason = 0xFEU; /* Unsupported operation; REARM is deliberately not aliased. */
        }

        (void)memset(out, 0, 32U);
        out[0] = ROBOT_MOTION_SCHEMA_VERSION;
        out[1] = ROBOT_APPLICATION_TYPE_BENCH_CONTROL_RESPONSE;
        bench_put_u16(out + 4U, 20U);
        response_message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U)
            bench->next_message_id = 1U;
        bench_put_u32(out + 8U, response_message_id);
        bench_put_u32(out + 12U, request_message_id);
        bench_put_u32(out + 16U, request_id);
        out[20U] = operation;
        out[21U] = (result != 0U) ? 1U : 0U;
        out[22U] = state;
        out[23U] = reason;
        out[24U] = armed;
        bench_put_u32(out + 28U, fault_flags);
        bench->request.status = CZAR_STATUS_OK;
        bench->response_payload_len = 32U;
        bench->processed = 1U;
        return 1U;
    }

    /*
     * Peripheral commands use an independent per-actuator manager. The default
     * bench backend reports all four channels unavailable, so ON is rejected
     * until a real, commissioned adapter replaces the backend callbacks.
     */
    if (route == ROBOT_APPLICATION_ROUTE_PERIPHERAL_COMMAND)
    {
        RobotControlPeripheralCommand peripheral_command;
        RobotControlPeripheralStatus peripheral_status;
        uint8_t link_alive;
        uint32_t watchdog_expired;

        decode_status = RobotControlLinkV1_DecodePeripheralCommand(
            bench->request_payload,
            bench->request_payload_len,
            &peripheral_command);
        if (decode_status != ROBOT_MOTION_STATUS_OK)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->application_decode_errors++;
            bench->response_payload_len = 0U;
            bench->processed = 1U;
            return 1U;
        }

        watchdog_expired = RobotControlDispatcher_IsLinkWatchdogExpired(
            &bench->control_dispatcher,
            bench->rx_timestamp_us,
            ROBOT_MOTION_BENCH_LINK_WATCHDOG_TIMEOUT_US);
        link_alive = (watchdog_expired == 0U) ? 1U : 0U;

        (void)RobotPeripheralController_Process(
            &bench->peripheral_controller,
            &peripheral_command,
            bench->rx_timestamp_us,
            link_alive,
            &peripheral_status);

        response_message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U)
            bench->next_message_id = 1U;

        peripheral_status.message_id = response_message_id;
        if (RobotControlLinkV1_EncodePeripheralStatus(
                &peripheral_status,
                bench->response_payload,
                sizeof(bench->response_payload),
                &encoded_length) != ROBOT_MOTION_STATUS_OK)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->response_payload_len = 0U;
            bench->application_decode_errors++;
        }
        else
        {
            bench->request.status = CZAR_STATUS_OK;
            bench->response_payload_len = (uint16_t)encoded_length;
        }
        bench->processed = 1U;
        return 1U;
    }

    /*
     * The application dispatcher owns HEARTBEAT and MOTION_COMMAND routing.
     * It records heartbeat reception time and queues commands only when the
     * firmware-owned Motion Controller has declared itself ready. Readiness
     * is established by the controller's accepted ARM path, never by Android.
     * P0 STOP remains accepted independently of readiness.
     */
    if ((route == ROBOT_APPLICATION_ROUTE_HEARTBEAT) ||
        (route == ROBOT_APPLICATION_ROUTE_MOTION_COMMAND) ||
        (route == ROBOT_APPLICATION_ROUTE_DRIVE_PRESET))
    {
        uint8_t handled = 0U;
        size_t control_length = 0U;

        decode_status = RobotControlDispatcher_Process(
            &bench->control_dispatcher,
            bench->request.session_id,
            bench->rx_timestamp_us,
            bench->request_payload,
            bench->request_payload_len,
            bench->next_message_id,
            bench->response_payload,
            sizeof(bench->response_payload),
            &control_length,
            &handled);

        if (handled != 0U)
        {
            if (decode_status == ROBOT_MOTION_STATUS_OK)
            {
                if (route == ROBOT_APPLICATION_ROUTE_HEARTBEAT)
                {
                    RobotControlHeartbeat heartbeat;
                    if (RobotControlLinkV1_DecodeHeartbeat(bench->request_payload,
                            bench->request_payload_len, &heartbeat) == ROBOT_MOTION_STATUS_OK)
                        (void)RobotMotionDiagnosticRing_Push(&bench->diagnostic_ring,
                            bench->rx_timestamp_us, ROBOT_MOTION_DIAG_EVENT_HEARTBEAT_STATE,
                            ROBOT_MOTION_DIAG_SOURCE_CONTROL_DISPATCHER, 0U, 0U, 1,
                            (int32_t)heartbeat.heartbeat_counter,
                            (uint32_t)bench->request.session_id,
                            (uint32_t)(bench->rx_timestamp_us -
                                bench->control_dispatcher.last_heartbeat_us));
                }
                else
                {
                    RobotControlMotionStatus motion_status;
                    if (RobotControlLinkV1_DecodeMotionStatus(bench->response_payload,
                            control_length, &motion_status) == ROBOT_MOTION_STATUS_OK)
                    {
                        RobotControlMotionCommand motion_command;
                        int32_t command_code = 0;
                        if (RobotControlLinkV1_DecodeMotionCommand(bench->request_payload,
                                bench->request_payload_len, &motion_command) == ROBOT_MOTION_STATUS_OK)
                            command_code = motion_command.command_code;
                        (void)RobotMotionDiagnosticRing_Push(&bench->diagnostic_ring,
                            bench->rx_timestamp_us, ROBOT_MOTION_DIAG_EVENT_MOTION_COMMAND_RESULT,
                            ROBOT_MOTION_DIAG_SOURCE_CONTROL_DISPATCHER, 0U,
                            motion_status.command_id, command_code,
                            motion_status.command_result, motion_status.motion_state,
                            motion_status.fault_flags);

                        /*
                         * Queue-state observation closes the gap between command
                         * acceptance and the next controller Step. It records the
                         * actual slot contents after STOP priority/cancellation has
                         * been applied by the dispatcher.
                         */
                        (void)RobotMotionDiagnosticRing_Push(
                            &bench->diagnostic_ring, bench->rx_timestamp_us,
                            ROBOT_MOTION_DIAG_EVENT_DISPATCH_QUEUE_STATE,
                            ROBOT_MOTION_DIAG_SOURCE_CONTROL_DISPATCHER, 0U,
                            motion_status.command_id, command_code,
                            motion_status.command_result,
                            (uint32_t)bench->control_dispatcher.stop_slot.valid |
                                ((uint32_t)bench->control_dispatcher.set_motion_slot.valid << 8) |
                                ((uint32_t)bench->control_dispatcher.motion_controller_ready << 16),
                            (uint32_t)bench->control_dispatcher.motion_state);
                    }
                }
            }
            if (decode_status != ROBOT_MOTION_STATUS_OK)
            {
                bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
                bench->application_decode_errors++;
                bench->response_payload_len = 0U;
            }
            else
            {
                bench->request.status = CZAR_STATUS_OK;
                bench->response_payload_len = (uint16_t)control_length;
                bench->next_message_id++;
                if (bench->next_message_id == 0U)
                    bench->next_message_id = 1U;
            }
            bench->processed = 1U;
            return 1U;
        }
    }

    if (route != ROBOT_APPLICATION_ROUTE_IMU_BATCH)
    {
        bench->request.status = CZAR_STATUS_UNSUPPORTED_TYPE;
        bench->unsupported_application_types++;
        bench->response_payload_len = 0U;
        bench->processed = 1U;
        return 1U;
    }

    decode_status = RobotMotion_DecodeImuBatch(bench->request_payload,
                                                bench->request_payload_len,
                                                &bench->decoded_batch);
    if (decode_status == ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE)
    {
        bench->request.status = CZAR_STATUS_UNSUPPORTED_TYPE;
        bench->unsupported_application_types++;
        bench->response_payload_len = 0U;
        bench->processed = 1U;
        return 1U;
    }
    if (decode_status != ROBOT_MOTION_STATUS_OK)
    {
        bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
        bench->application_decode_errors++;
        bench->response_payload_len = 0U;
        bench->processed = 1U;
        return 1U;
    }

    detector_start = clock_fn(context);
    if (bench->config_active != 0U)
    {
        RobotMotionDetectorV2Result adaptive_result;
        RobotMotionResultV2 motion_result_v2;
        RobotMotionDetectorV2Diagnostic diagnostic;
        uint8_t led_action;

        bench->last_detector_batch_message_id = bench->decoded_batch.message_id;
        bench->last_detector_trigger_sample_sequence = 0U;
        bench->last_detector_trigger_sensor_id = 0U;
        RobotMotionDetectorV2_ProcessBatchWithTrace(&bench->adaptive_detector,
                                           &bench->config,
                                           &bench->decoded_batch,
                                           &adaptive_result,
                                           trace_fn,
                                           trace_context);
        if (bench->adaptive_detector.event_pending != 0U)
        {
            bench->last_detector_trigger_sample_sequence =
                bench->adaptive_detector.pending_trigger_sample_sequence;
            bench->last_detector_trigger_sensor_id =
                bench->adaptive_detector.pending_trigger_sensor_id;
        }
        else
        {
            bench->last_detector_trigger_sample_sequence =
                adaptive_result.trigger_sample_sequence;
            bench->last_detector_trigger_sensor_id =
                adaptive_result.trigger_sensor_id;
        }
        (void)memset(&motion_result_v2, 0, sizeof(motion_result_v2));
        motion_result_v2.in_reply_to_message_id = bench->decoded_batch.message_id;
        motion_result_v2.detector_id = ROBOT_MOTION_DETECTOR_ADAPTIVE_V2;
        motion_result_v2.event_type = adaptive_result.event_type;
        motion_result_v2.axis_id = adaptive_result.axis_id;
        motion_result_v2.config_id = bench->config.config_id;
        motion_result_v2.trigger_sensor_id = adaptive_result.trigger_sensor_id;
        motion_result_v2.trigger_sample_sequence = adaptive_result.trigger_sample_sequence;
        motion_result_v2.trigger_event_timestamp_ns = adaptive_result.trigger_event_timestamp_ns;
        motion_result_v2.records_received = bench->decoded_batch.record_count;
        motion_result_v2.records_used = adaptive_result.records_used;
        motion_result_v2.records_rejected = adaptive_result.records_rejected;
        motion_result_v2.result_flags = ROBOT_MOTION_RESULT_FLAG_DECISION_VALID;
        if (motion_result_v2.event_type != ROBOT_MOTION_V2_EVENT_NONE)
        {
            motion_result_v2.event_id = bench->next_event_id++;
            if (bench->next_event_id == 0U) bench->next_event_id = 1U;
            bench->detector_events++;
        }
        led_action = event_led_action_v2(motion_result_v2.event_type,
                                         motion_result_v2.axis_id);
        if ((led_action != ROBOT_MOTION_V2_LED_NONE) &&
            (led_fn != NULL) && (led_fn(context, led_action) != 0U))
        {
            motion_result_v2.led_action = led_action;
            motion_result_v2.result_flags |= ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED;
        }
        detector_end = clock_fn(context);
        motion_result_v2.analysis_duration_us = detector_end - detector_start;
        response_message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U) bench->next_message_id = 1U;
        /* Larger V2 diagnostic snapshots are event-triggered only. */
        if (motion_result_v2.event_type != ROBOT_MOTION_V2_EVENT_NONE)
        {
            RobotMotionDetectorV2_GetDiagnostic(&bench->adaptive_detector,
                                                bench->decoded_batch.last_event_timestamp_ns,
                                                &diagnostic);
            if (RobotMotionV2_EncodeDiagnosticResult(response_message_id,
                                                      &motion_result_v2,
                                                      &diagnostic,
                                                      bench->response_payload,
                                                      sizeof(bench->response_payload),
                                                      &encoded_length) != ROBOT_MOTION_STATUS_OK)
                encoded_length = 0U;
        }
        else if (RobotMotionV2_EncodeResult(response_message_id, &motion_result_v2,
                                            bench->response_payload,
                                            sizeof(bench->response_payload),
                                            &encoded_length) != ROBOT_MOTION_STATUS_OK)
            encoded_length = 0U;
        if (encoded_length == 0U)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->response_payload_len = 0U;
            bench->application_decode_errors++;
        }
        else
        {
            bench->request.status = CZAR_STATUS_OK;
            bench->response_payload_len = (uint16_t)encoded_length;
        }
    }
    else
    {
        RobotMotionResult motion_result;
        uint8_t led_action;
        (void)detect_batch(bench, &bench->decoded_batch, 0U, &motion_result);
        detector_end = clock_fn(context);
        motion_result.analysis_duration_us = detector_end - detector_start;
        led_action = event_led_action_v1(motion_result.event_type);
        if ((led_action != ROBOT_MOTION_LED_NONE) &&
            (led_fn != NULL) && (led_fn(context, led_action) != 0U))
        {
            motion_result.led_action = led_action;
            motion_result.result_flags |= ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED;
        }
        response_message_id = bench->next_message_id++;
        if (bench->next_message_id == 0U) bench->next_message_id = 1U;
        if (RobotMotion_EncodeMotionResult(response_message_id,
                                           &motion_result,
                                           bench->response_payload,
                                           sizeof(bench->response_payload),
                                           &encoded_length) != ROBOT_MOTION_STATUS_OK)
        {
            bench->request.status = CZAR_STATUS_PAYLOAD_ERROR;
            bench->response_payload_len = 0U;
            bench->application_decode_errors++;
        }
        else
        {
            bench->request.status = CZAR_STATUS_OK;
            bench->response_payload_len = (uint16_t)encoded_length;
        }
    }

    bench->processed = 1U;
    return 1U;
}

uint8_t RobotMotionBench_Process(RobotMotionBench *bench,
                                 RobotMotionBenchClockFn clock_fn,
                                 RobotMotionBenchLedFn led_fn,
                                 void *context)
{
    return RobotMotionBench_ProcessWithTrace(bench, clock_fn, led_fn,
                                             context, NULL, NULL);
}

uint8_t RobotMotionBench_IsProcessed(const RobotMotionBench *bench)
{
    return ((bench != NULL) && (bench->occupied != 0U) &&
            (bench->processed != 0U)) ? 1U : 0U;
}

uint8_t RobotMotionBench_GetResponse(const RobotMotionBench *bench,
                                     const CzarRequest **out_request,
                                     const uint8_t **out_payload,
                                     uint16_t *out_payload_len)
{
    if ((bench == NULL) || (bench->occupied == 0U) ||
        (bench->processed == 0U) || (out_request == NULL) ||
        (out_payload == NULL) || (out_payload_len == NULL))
        return 0U;

    *out_request = &bench->request;
    *out_payload = (bench->response_payload_len > 0U) ?
                   bench->response_payload : NULL;
    *out_payload_len = bench->response_payload_len;
    return 1U;
}

void RobotMotionBench_ServicePeripherals(RobotMotionBench *bench,
                                         uint32_t now_us)
{
    uint8_t link_alive;

    if (bench == NULL)
        return;

    link_alive = (RobotControlDispatcher_IsLinkWatchdogExpired(
        &bench->control_dispatcher,
        now_us,
        ROBOT_MOTION_BENCH_LINK_WATCHDOG_TIMEOUT_US) == 0U) ? 1U : 0U;

    RobotPeripheralController_Step(&bench->peripheral_controller,
                                   now_us,
                                   link_alive);
}

void RobotMotionBench_Complete(RobotMotionBench *bench)
{
    if (bench == NULL)
        return;
    bench->occupied = 0U;
    bench->processed = 0U;
    bench->request.payload = NULL;
    bench->request_payload_len = 0U;
    bench->response_payload_len = 0U;
}
