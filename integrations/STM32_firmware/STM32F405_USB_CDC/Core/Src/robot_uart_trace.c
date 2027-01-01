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
    static const uint32_t table[16] = {
        0x00000000U,0x1db71064U,0x3b6e20c8U,0x26d930acU,
        0x76dc4190U,0x6b6b51f4U,0x4db26158U,0x5005713cU,
        0xedb88320U,0xf00f9344U,0xd6d6a3e8U,0xcb61b38cU,
        0x9b64c2b0U,0x86d3d2d4U,0xa00ae278U,0xbdbdf21cU
    };
    uint32_t crc = 0xffffffffU;
    while (n--) {
        crc ^= *p++;
        crc = (crc >> 4U) ^ table[crc & 15U];
        crc = (crc >> 4U) ^ table[crc & 15U];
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

static void put16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8U);
}
static void put32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4U; ++i) p[i] = (uint8_t)(value >> (8U * i));
}

void RobotUartTrace_OfferSnapshot(RobotUartTrace *trace, const RobotUartSnapshot *snapshot)
{
    if (++trace->snapshot_sequence == 0U) trace->snapshot_sequence = 1U;
    if (trace->snapshot_count == ROBOT_UART_SNAPSHOT_CAPACITY) {
        trace->snapshot_drops++;
        return;
    }
    RobotUartSnapshot *s = &trace->snapshots[trace->snapshot_head];
    *s = *snapshot;
    s->sequence = trace->snapshot_sequence;
    s->event_drops = trace->drops;
    s->snapshot_drops = trace->snapshot_drops;
    s->event_count = trace->count;
    s->snapshot_count = trace->snapshot_count;
    trace->snapshot_head = (uint16_t)((trace->snapshot_head + 1U) % ROBOT_UART_SNAPSHOT_CAPACITY);
    trace->snapshot_count++;
}

static void encode_wheel(uint8_t *p, const RobotUartWheelSnapshot *w)
{
    put32(p, (uint32_t)w->target_mm_s);
    put32(p+4, (uint32_t)w->speed_mm_s);
    put32(p+8, w->expected_period_us);
    put32(p+12, w->measured_period_us);
    put32(p+16, w->edge_age_us);
    put32(p+20, w->pulse_count);
    put16(p+24, (uint16_t)w->requested_duty);
    put16(p+26, (uint16_t)w->applied_duty);
    put16(p+28, w->startup_baseline);
    p[30] = w->mode; p[31] = w->startup_status;
    p[32] = w->feedback_status; p[33] = w->correction_kind;
    put16(p+34, (uint16_t)w->correction_delta);
    put32(p+36, w->correction_us);
    put32(p+40, w->normal_up);
    put32(p+44, w->normal_down);
    put32(p+48, w->recovery);
    put32(p+52, w->ccr);
    put32(p+56, w->arr);
}

uint8_t RobotUartTrace_PeekSnapshot(const RobotUartTrace *trace,
    uint8_t out[ROBOT_UART_SNAPSHOT_FRAME_SIZE])
{
    if (trace->snapshot_count == 0U) return 0U;
    const RobotUartSnapshot *s = &trace->snapshots[trace->snapshot_tail];
    memcpy(out, "RDS1", 4U);
    put32(out+4, s->sequence); put32(out+8, s->capture_us);
    put32(out+12, s->feedback_us); put32(out+16, s->command_id);
    put32(out+20, s->fault_flags); put32(out+24, s->flags);
    put32(out+28, s->event_drops); put32(out+32, s->snapshot_drops);
    put16(out+36, s->event_count); put16(out+38, s->snapshot_count);
    encode_wheel(out+40, &s->wheel[0]);
    encode_wheel(out+100, &s->wheel[1]);
    put32(out+160, crc32(out, 160U));
    return 1U;
}

void RobotUartTrace_ConsumeSnapshot(RobotUartTrace *trace)
{
    if (trace->snapshot_count == 0U) return;
    trace->snapshot_tail = (uint16_t)((trace->snapshot_tail + 1U) % ROBOT_UART_SNAPSHOT_CAPACITY);
    trace->snapshot_count--;
    trace->snapshot_submitted++;
}
