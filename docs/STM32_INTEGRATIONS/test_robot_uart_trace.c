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
    return 0;
}
