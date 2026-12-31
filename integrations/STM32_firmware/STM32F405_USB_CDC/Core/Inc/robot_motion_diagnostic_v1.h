#ifndef ROBOT_MOTION_DIAGNOSTIC_V1_H
#define ROBOT_MOTION_DIAGNOSTIC_V1_H

#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_MOTION_DIAG_TYPE_REQUEST  0x1BU
#define ROBOT_MOTION_DIAG_TYPE_RESPONSE 0x1CU
#define ROBOT_MOTION_DIAG_REQUEST_BODY_SIZE 4U
#define ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE 20U
#define ROBOT_MOTION_DIAG_RECORD_SIZE 32U
#define ROBOT_MOTION_DIAG_MAX_RECORDS 8U
#define ROBOT_MOTION_DIAG_RING_CAPACITY 128U
/* Keep one slot available for the first latched traction-fault snapshot. */
#define ROBOT_MOTION_DIAG_RING_CRITICAL_RESERVE 1U
#define ROBOT_MOTION_DIAG_RING_NORMAL_CAPACITY \
    (ROBOT_MOTION_DIAG_RING_CAPACITY - ROBOT_MOTION_DIAG_RING_CRITICAL_RESERVE)
#define ROBOT_MOTION_DIAG_RESPONSE_MAX_SIZE (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE + ROBOT_MOTION_DIAG_MAX_RECORDS * ROBOT_MOTION_DIAG_RECORD_SIZE)

enum {
    ROBOT_MOTION_DIAG_EVENT_ARM_REQUEST=0x0001U, ROBOT_MOTION_DIAG_EVENT_ARM_RESULT=0x0002U,
    ROBOT_MOTION_DIAG_EVENT_DISARM_REQUEST=0x0003U, ROBOT_MOTION_DIAG_EVENT_DISARM_RESULT=0x0004U,
    ROBOT_MOTION_DIAG_EVENT_RELAY_PERMIT_ACTION=0x0005U, ROBOT_MOTION_DIAG_EVENT_HEARTBEAT_STATE=0x0006U,
    ROBOT_MOTION_DIAG_EVENT_MOTION_COMMAND_RESULT=0x0007U, ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STATE=0x0008U,
    ROBOT_MOTION_DIAG_EVENT_FEEDBACK_READ=0x0009U, ROBOT_MOTION_DIAG_EVENT_WHEEL_FEEDBACK=0x000AU,
    ROBOT_MOTION_DIAG_EVENT_WHEEL_CONTROL_MODE=0x000BU, ROBOT_MOTION_DIAG_EVENT_WHEEL_TARGET=0x000CU,
    ROBOT_MOTION_DIAG_EVENT_PI_OUTPUT=0x000DU, ROBOT_MOTION_DIAG_EVENT_DIRECTION_PREPARE=0x000EU,
    ROBOT_MOTION_DIAG_EVENT_SET_WHEEL_RESULT=0x000FU, ROBOT_MOTION_DIAG_EVENT_OUTPUT_FAULT=0x0010U,
    ROBOT_MOTION_DIAG_EVENT_PWM_REGISTER_SNAPSHOT=0x0011U, ROBOT_MOTION_DIAG_EVENT_GPIO_REGISTER_SNAPSHOT=0x0012U,
    ROBOT_MOTION_DIAG_EVENT_SESSION_CHANGE=0x0013U, ROBOT_MOTION_DIAG_EVENT_WATCHDOG_EXPIRED=0x0014U,
    ROBOT_MOTION_DIAG_EVENT_COMMAND_LEASE_EXPIRED=0x0015U,
    ROBOT_MOTION_DIAG_EVENT_COMMAND_DEQUEUED=0x0016U,
    ROBOT_MOTION_DIAG_EVENT_APPLY_BODY_VELOCITY_RESULT=0x0017U,
    ROBOT_MOTION_DIAG_EVENT_STARTUP_OUTPUT_APPLIED=0x0018U,
    ROBOT_MOTION_DIAG_EVENT_DISPATCH_QUEUE_STATE=0x0019U,
    ROBOT_MOTION_DIAG_EVENT_SCHEDULER_OVERRUN=0x001AU,
    ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STEP_ENTER=0x001BU,
    ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STEP_EXIT=0x001CU,
    ROBOT_MOTION_DIAG_EVENT_SCHEDULER_REARM_ATTEMPT=0x001DU,
    ROBOT_MOTION_DIAG_EVENT_SERVICE_STAGE_TIMING=0x001EU,
    ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT=0x001FU
};
enum {
    ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP=1U, ROBOT_MOTION_DIAG_SOURCE_CONTROL_DISPATCHER=2U,
    ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER=3U, ROBOT_MOTION_DIAG_SOURCE_RELAY_PERMIT_POLICY=4U,
    ROBOT_MOTION_DIAG_SOURCE_ESTOP_RELAY_GPIO=5U, ROBOT_MOTION_DIAG_SOURCE_VACUUM_PLATFORM_ADAPTER=6U,
    ROBOT_MOTION_DIAG_SOURCE_WHEEL_ENCODER=7U, ROBOT_MOTION_DIAG_SOURCE_WHEEL_ESTIMATOR_PI=8U,
    ROBOT_MOTION_DIAG_SOURCE_L298N_OUTPUT=9U, ROBOT_MOTION_DIAG_SOURCE_STM32_TIMER_GPIO=10U
};

typedef struct {
    uint32_t record_sequence;
    uint32_t stm32_timestamp_us;
    uint16_t event_code;
    uint8_t source_id;
    uint8_t event_flags;
    uint32_t command_id;
    int32_t arg0;
    int32_t arg1;
    uint32_t arg2;
    uint32_t arg3;
} RobotMotionDiagnosticRecord;

/* Called synchronously by the main-loop producer, even on USB ring overflow.
 * The record is borrowed only for this call; observer must copy, never block. */
typedef void (*RobotMotionDiagnosticRecordObserverFn)(void *context,
    const RobotMotionDiagnosticRecord *record);

typedef struct {
    uint16_t head;
    uint16_t tail;
    uint16_t count;
    uint16_t reserved;
    uint32_t next_sequence;
    uint32_t total_drops;
    uint8_t overflow_seen;
    uint8_t reserved_flags[3];
    RobotMotionDiagnosticRecordObserverFn observer;
    void *observer_context;
    RobotMotionDiagnosticRecord records[ROBOT_MOTION_DIAG_RING_CAPACITY];
} RobotMotionDiagnosticRing;

typedef struct {
    uint8_t max_records;
    uint32_t message_id;
} RobotMotionDiagnosticRequest;

void RobotMotionDiagnosticRing_Init(RobotMotionDiagnosticRing *ring);
void RobotMotionDiagnosticRing_SetObserver(RobotMotionDiagnosticRing *ring,
    RobotMotionDiagnosticRecordObserverFn observer, void *context);
void RobotMotionDiagnosticV1_EncodeRecord(uint8_t *out,
    const RobotMotionDiagnosticRecord *record);
uint8_t RobotMotionDiagnosticRing_Push(RobotMotionDiagnosticRing *ring,
                                       uint32_t timestamp_us, uint16_t event_code,
                                       uint8_t source_id, uint8_t event_flags,
                                       uint32_t command_id, int32_t arg0, int32_t arg1,
                                       uint32_t arg2, uint32_t arg3);
/* Uses the reserved slot; intended only for one latched fault snapshot. */
uint8_t RobotMotionDiagnosticRing_PushCritical(
    RobotMotionDiagnosticRing *ring, uint32_t timestamp_us, uint16_t event_code,
    uint8_t source_id, uint8_t event_flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3);
uint8_t RobotMotionDiagnosticV1_DecodeRequest(const uint8_t *payload, size_t length,
                                               RobotMotionDiagnosticRequest *out);
uint8_t RobotMotionDiagnosticV1_EncodeResponse(
    RobotMotionDiagnosticRing *ring, const RobotMotionDiagnosticRequest *request,
    uint32_t response_message_id, uint8_t *out, size_t capacity, size_t *out_length);

#ifdef __cplusplus
}
#endif
#endif
