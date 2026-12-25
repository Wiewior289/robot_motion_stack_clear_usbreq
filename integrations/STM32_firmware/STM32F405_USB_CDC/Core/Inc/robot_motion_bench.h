#ifndef ROBOT_MOTION_BENCH_H
#define ROBOT_MOTION_BENCH_H

#include <stdint.h>
#include "czar_protocol.h"
#include "robot_motion_payload_v1.h"
#include "robot_motion_config_v1.h"
#include "robot_motion_detector_v2.h"
#include "robot_control_dispatcher.h"
#include "robot_peripheral_controller.h"
#include "robot_service_timing_probe.h"
#include "robot_motion_diagnostic_v1.h"
#include "robot_traction_startup_duty_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initial bench-only thresholds. These are engineering starting values, not
 * protocol fields or calibrated collision/lift limits. Tune against recorded
 * Exynos data before interpreting the detector as a physical classifier.
 */
#define ROBOT_MOTION_BENCH_IMPACT_MAGNITUDE_MPS2       25.0f
#define ROBOT_MOTION_BENCH_IMPACT_REARM_MPS2           15.0f
#define ROBOT_MOTION_BENCH_LIFT_Z_THRESHOLD_MPS2       14.0f
#define ROBOT_MOTION_BENCH_LIFT_Z_REARM_MPS2           10.0f
#define ROBOT_MOTION_BENCH_LIFT_PERSISTENCE_NS        60000000ULL

/* Bench defaults only. Physical channels remain unavailable until mapped/commissioned. */
#define ROBOT_MOTION_BENCH_PERIPHERAL_MAX_LEASE_US 5000000UL
#define ROBOT_MOTION_BENCH_LINK_WATCHDOG_TIMEOUT_US 1500000UL

typedef uint32_t (*RobotMotionBenchClockFn)(void *context);
typedef uint8_t (*RobotMotionBenchLedFn)(void *context, uint8_t action);
typedef RobotMotionDetectorV2TraceFn RobotMotionBenchTraceFn;

/* Firmware-owned control endpoint; keeps the bench router HAL/controller agnostic. */
typedef uint8_t (*RobotMotionBenchControlFn)(
    void *context, uint8_t operation, uint32_t now_us,
    uint8_t *out_state, uint8_t *out_reason,
    uint8_t *out_armed, uint32_t *out_fault_flags);

typedef uint8_t (*RobotMotionBenchStartupDutyFn)(
    void *context, uint16_t left_permille, uint16_t right_permille,
    uint32_t now_us, RobotTractionStartupDutyV1Response *out_response);

typedef struct
{
    CzarRequest request;
    RobotMotionImuBatch decoded_batch; /* Static BSS storage, not a large main-stack object. */
    uint8_t request_payload[CZAR_MAX_PAYLOAD_SIZE];
    uint16_t request_payload_len;
    uint32_t rx_timestamp_us;

    uint8_t response_payload[CZAR_MAX_PAYLOAD_SIZE];
    RobotMotionDiagnosticRing diagnostic_ring;
    RobotMotionConfig config;
    uint32_t config_session_id;
    uint8_t config_active;
    uint32_t last_detector_batch_message_id;
    uint32_t last_detector_trigger_sample_sequence;
    uint16_t last_detector_trigger_sensor_id;
    RobotMotionDetectorV2 adaptive_detector;
    RobotControlDispatcher control_dispatcher;
    RobotPeripheralController peripheral_controller;
    RobotServiceTimingProbe *service_timing_probe;
    RobotMotionBenchControlFn control_fn;
    void *control_context;
    RobotMotionBenchStartupDutyFn startup_duty_fn;
    void *startup_duty_context;
    uint8_t service_timing_reset_pending;
    uint16_t response_payload_len;

    uint32_t next_message_id;
    uint32_t next_event_id;
    uint64_t lift_since_ns;
    int8_t lift_direction;
    uint8_t lift_latched;
    uint8_t impact_latched;
    uint8_t occupied;
    uint8_t processed;

    uint32_t accepted_requests;
    uint32_t rejected_busy_requests;
    uint32_t application_decode_errors;
    uint32_t unsupported_application_types;
    uint32_t detector_events;
    uint32_t config_updates;
    uint32_t config_rejections;
} RobotMotionBench;

void RobotMotionBench_Init(RobotMotionBench *bench);
uint8_t RobotMotionBench_DiagnosticPush(RobotMotionBench *bench,
    uint32_t timestamp_us, uint16_t event_code, uint8_t source_id, uint8_t event_flags,
    uint32_t command_id, int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3);
void RobotMotionBench_SetServiceTimingProbe(RobotMotionBench *bench,
                                            RobotServiceTimingProbe *probe);
void RobotMotionBench_SetControlHandler(RobotMotionBench *bench,
                                        RobotMotionBenchControlFn control_fn,
                                        void *control_context);
void RobotMotionBench_SetStartupDutyHandler(
    RobotMotionBench *bench, RobotMotionBenchStartupDutyFn startup_duty_fn,
    void *startup_duty_context);
uint8_t RobotMotionBench_ApplyPendingServiceTimingReset(RobotMotionBench *bench);
uint8_t RobotMotionBench_Accept(RobotMotionBench *bench,
                                const CzarRequest *request,
                                uint32_t rx_timestamp_us);
uint8_t RobotMotionBench_Process(RobotMotionBench *bench,
                                 RobotMotionBenchClockFn clock_fn,
                                 RobotMotionBenchLedFn led_fn,
                                 void *context);
uint8_t RobotMotionBench_ProcessWithTrace(RobotMotionBench *bench,
                                 RobotMotionBenchClockFn clock_fn,
                                 RobotMotionBenchLedFn led_fn,
                                 void *context,
                                 RobotMotionBenchTraceFn trace_fn,
                                 void *trace_context);
uint8_t RobotMotionBench_IsProcessed(const RobotMotionBench *bench);
uint8_t RobotMotionBench_GetResponse(const RobotMotionBench *bench,
                                     const CzarRequest **out_request,
                                     const uint8_t **out_payload,
                                     uint16_t *out_payload_len);
void RobotMotionBench_Complete(RobotMotionBench *bench);
void RobotMotionBench_ServicePeripherals(RobotMotionBench *bench,
                                         uint32_t now_us);

#ifdef __cplusplus
}
#endif

#endif
