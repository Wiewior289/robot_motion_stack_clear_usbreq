#include "robot_uart_trace.h"
#include <string.h>

void RobotUartTrace_Init(RobotUartTrace *trace)
{
    memset(trace, 0, sizeof(*trace));
}

void RobotUartTrace_Observe(void *context, const RobotMotionDiagnosticRecord *record)
{
    RobotUartTrace *trace = context;
    if (trace->count == ROBOT_UART_TRACE_CAPACITY) {
        trace->drops++;
        return;
    }
    trace->records[trace->head] = *record;
    trace->head = (uint16_t)((trace->head + 1U) % ROBOT_UART_TRACE_CAPACITY);
    trace->count++;
}

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc = 0xffffffffU;
    while (n--) {
        crc ^= *p++;
        for (unsigned bit = 0; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}

uint8_t RobotUartTrace_Peek(const RobotUartTrace *trace,
    uint8_t out[ROBOT_UART_TRACE_FRAME_SIZE])
{
    uint32_t crc;
    if (trace->count == 0U) return 0U;
    memcpy(out, "RDL1", 4U);
    RobotMotionDiagnosticV1_EncodeRecord(out + 4U, &trace->records[trace->tail]);
    crc = crc32(out, 36U);
    for (unsigned i = 0; i < 4U; ++i)
        out[36U + i] = (uint8_t)(crc >> (8U * i));
    return 1U;
}

void RobotUartTrace_Consume(RobotUartTrace *trace)
{
    if (trace->count == 0U) return;
    trace->tail = (uint16_t)((trace->tail + 1U) % ROBOT_UART_TRACE_CAPACITY);
    trace->count--;
    trace->submitted++;
}
