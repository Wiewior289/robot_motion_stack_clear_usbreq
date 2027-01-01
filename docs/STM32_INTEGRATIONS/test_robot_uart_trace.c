#include "robot_uart_trace.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    RobotMotionDiagnosticRing usb;
    RobotUartTrace trace;
    uint8_t bytes[ROBOT_UART_TRACE_FRAME_SIZE];
    unsigned i;
    RobotMotionDiagnosticRing_Init(&usb);
    RobotUartTrace_Init(&trace);
    RobotMotionDiagnosticRing_SetObserver(&usb, RobotUartTrace_Observe, &trace);

    for (i=0; i<ROBOT_MOTION_DIAG_RING_NORMAL_CAPACITY; i++) {
        assert(RobotMotionDiagnosticRing_Push(&usb, 123U, 0x10U, 9U, 0U,
            77U, -1, 2, 3U, 4U));
        assert(RobotUartTrace_Peek(&trace, bytes));
        assert(memcmp(bytes, "RDL1", 4U)==0);
        assert(bytes[4] == i+1U && bytes[8] == 123U && bytes[20] == 0xffU);
        assert(trace.count == 1U); /* Peeking never consumes. */
        RobotUartTrace_Consume(&trace);
    }
    assert(!RobotMotionDiagnosticRing_Push(&usb, 123U, 0x10U, 9U, 0U, 77U, -1, 2, 3U, 4U));
    assert(usb.total_drops == 1U && trace.count == 1U && trace.drops == 0U);
    assert(RobotUartTrace_Peek(&trace, bytes) && bytes[4] == 128U);
    /* Serialize a golden frame for the Python decoder integration test. */
    for (i=0; i<sizeof(bytes); i++) printf("%02x", bytes[i]);
    puts("");
    RobotUartTrace_Consume(&trace);
    assert(RobotMotionDiagnosticRing_PushCritical(&usb, 456U, 0x1fU, 6U, 0U, 77U, 0, 0, 0U, 0U));
    assert(RobotUartTrace_Peek(&trace, bytes) && bytes[4] == 129U);
    RobotUartTrace_Consume(&trace);
    for (i=0; i<ROBOT_UART_TRACE_CAPACITY+1U; ++i)
        (void)RobotMotionDiagnosticRing_Push(&usb, i, 1U, 1U, 0U, 0U, 0, 0, 0U, 0U);
    assert(trace.count == ROBOT_UART_TRACE_CAPACITY && trace.drops == 1U);
    assert(RobotUartTrace_Peek(&trace, bytes) && bytes[4] == 130U);
    for (i=0; i<ROBOT_UART_TRACE_CAPACITY; ++i) RobotUartTrace_Consume(&trace);
    assert(!RobotUartTrace_Peek(&trace, bytes));
    RobotMotionDiagnosticRing_SetObserver(&usb, NULL, NULL);
    (void)RobotMotionDiagnosticRing_Push(&usb, 0U, 1U, 1U, 0U, 0U, 0, 0, 0U, 0U);
    assert(trace.count == 0U);
    RobotUartSnapshot snap = {0};
    uint8_t snapshot_bytes[ROBOT_UART_SNAPSHOT_FRAME_SIZE];
    snap.capture_us = 1234U; snap.feedback_us = 1200U; snap.command_id = 77U;
    snap.fault_flags = 0x10000000U; snap.flags = 0x3f8fU;
    snap.wheel[0] = (RobotUartWheelSnapshot){
        -120,-118,2219,2250,7,123,-425,-400,350,2,3,3,2,-25,900,2,3,4,400,999};
    snap.wheel[1] = (RobotUartWheelSnapshot){
        -120,-122,2219,2180,9,125,-375,-375,350,2,3,3,1,25,1000,5,6,7,375,999};
    assert(!RobotUartTrace_PeekSnapshot(&trace, snapshot_bytes));
    for (i=0; i<ROBOT_UART_SNAPSHOT_CAPACITY+1U; ++i)
        RobotUartTrace_OfferSnapshot(&trace, &snap);
    assert(trace.snapshot_count == ROBOT_UART_SNAPSHOT_CAPACITY && trace.snapshot_drops == 1U);
    assert(trace.count == 0U && trace.drops == 1U);
    assert(RobotUartTrace_PeekSnapshot(&trace, snapshot_bytes));
    assert(trace.snapshot_count == ROBOT_UART_SNAPSHOT_CAPACITY);
    assert(memcmp(snapshot_bytes, "RDS1", 4U) == 0 && snapshot_bytes[4] == 1U);
    for (i=0; i<sizeof(snapshot_bytes); ++i) printf("%02x", snapshot_bytes[i]);
    puts("");
    RobotUartTrace_ConsumeSnapshot(&trace);
    RobotUartTrace_OfferSnapshot(&trace, &snap);
    for (i=1; i<ROBOT_UART_SNAPSHOT_CAPACITY; ++i) RobotUartTrace_ConsumeSnapshot(&trace);
    assert(RobotUartTrace_PeekSnapshot(&trace, snapshot_bytes));
    assert(snapshot_bytes[4] == ROBOT_UART_SNAPSHOT_CAPACITY+2U && snapshot_bytes[32] == 1U);
    RobotUartTrace_ConsumeSnapshot(&trace);
    trace.snapshot_sequence = 0xffffffffU;
    RobotUartTrace_OfferSnapshot(&trace, &snap);
    assert(RobotUartTrace_PeekSnapshot(&trace, snapshot_bytes) && snapshot_bytes[4] == 1U);
    RobotUartTrace_ConsumeSnapshot(&trace);
    assert(!RobotUartTrace_PeekSnapshot(&trace, snapshot_bytes));
    return 0;
}
