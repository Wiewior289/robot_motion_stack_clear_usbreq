#ifndef ROBOT_UART_TRACE_H
#define ROBOT_UART_TRACE_H
#include "robot_motion_diagnostic_v1.h"

#ifndef ROBOT_UART_TRACE_ENABLE
#define ROBOT_UART_TRACE_ENABLE 0
#endif
#define ROBOT_UART_TRACE_CAPACITY 64U
#define ROBOT_UART_TRACE_FRAME_SIZE 40U
#define ROBOT_UART_TRACE_BAUD 921600U

/* One main-loop producer/consumer; DMA never reads the queue. */
typedef struct {
    RobotMotionDiagnosticRecord records[ROBOT_UART_TRACE_CAPACITY];
    uint16_t head, tail, count;
    uint32_t drops, submitted, transport_errors;
} RobotUartTrace;

void RobotUartTrace_Init(RobotUartTrace *trace);
void RobotUartTrace_Observe(void *context, const RobotMotionDiagnosticRecord *record);
/* Caller owns out until DMA completion; Peek does not remove a record. */
uint8_t RobotUartTrace_Peek(const RobotUartTrace *trace,
    uint8_t out[ROBOT_UART_TRACE_FRAME_SIZE]);
void RobotUartTrace_Consume(RobotUartTrace *trace);
#endif
