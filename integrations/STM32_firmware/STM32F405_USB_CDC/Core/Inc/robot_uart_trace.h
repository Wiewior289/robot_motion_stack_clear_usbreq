#ifndef ROBOT_UART_TRACE_H
#define ROBOT_UART_TRACE_H
#include "robot_motion_diagnostic_v1.h"

#ifndef ROBOT_UART_TRACE_ENABLE
#define ROBOT_UART_TRACE_ENABLE 0
#endif
#ifndef ROBOT_UART_SNAPSHOT_ENABLE
#define ROBOT_UART_SNAPSHOT_ENABLE ROBOT_UART_TRACE_ENABLE
#endif
#define ROBOT_UART_TRACE_CAPACITY 64U
#define ROBOT_UART_TRACE_FRAME_SIZE 40U
#define ROBOT_UART_SNAPSHOT_CAPACITY 8U
#define ROBOT_UART_SNAPSHOT_FRAME_SIZE 164U
#define ROBOT_UART_SNAPSHOT_PERIOD_US 10000U
#define ROBOT_UART_TRACE_BAUD 921600U

/* Wire encoding is explicit; these are native in-memory records, not packed. */
typedef struct {
    int32_t target_mm_s, speed_mm_s;
    uint32_t expected_period_us, measured_period_us, edge_age_us, pulse_count;
    int16_t requested_duty, applied_duty;
    uint16_t startup_baseline;
    uint8_t mode, startup_status, feedback_status, correction_kind;
    int16_t correction_delta;
    uint32_t correction_us, normal_up, normal_down, recovery, ccr, arr;
} RobotUartWheelSnapshot;

typedef struct {
    uint32_t sequence, capture_us, feedback_us, command_id, fault_flags, flags;
    uint32_t event_drops, snapshot_drops;
    uint16_t event_count, snapshot_count;
    RobotUartWheelSnapshot wheel[2];
} RobotUartSnapshot;

/* One main-loop producer/consumer; DMA never reads the queue. */
typedef struct {
    RobotMotionDiagnosticRecord records[ROBOT_UART_TRACE_CAPACITY];
    uint16_t head, tail, count;
    uint32_t drops, submitted, transport_errors;
    RobotUartSnapshot snapshots[ROBOT_UART_SNAPSHOT_CAPACITY];
    uint16_t snapshot_head, snapshot_tail, snapshot_count;
    uint32_t snapshot_sequence, snapshot_drops, snapshot_submitted;
} RobotUartTrace;

void RobotUartTrace_Init(RobotUartTrace *trace);
void RobotUartTrace_Observe(void *context, const RobotMotionDiagnosticRecord *record);
/* Caller owns out until DMA completion; Peek does not remove a record. */
uint8_t RobotUartTrace_Peek(const RobotUartTrace *trace,
    uint8_t out[ROBOT_UART_TRACE_FRAME_SIZE]);
void RobotUartTrace_Consume(RobotUartTrace *trace);
void RobotUartTrace_OfferSnapshot(RobotUartTrace *trace, const RobotUartSnapshot *snapshot);
uint8_t RobotUartTrace_PeekSnapshot(const RobotUartTrace *trace,
    uint8_t out[ROBOT_UART_SNAPSHOT_FRAME_SIZE]);
void RobotUartTrace_ConsumeSnapshot(RobotUartTrace *trace);
#endif
