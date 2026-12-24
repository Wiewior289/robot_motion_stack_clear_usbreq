#include <stdint.h>
#include <stddef.h>
#include "robot_control_scheduler.h"
#include "robot_motion_diagnostic_v1.h"
#define MB(o) (*(volatile uint32_t *)(0x20000000U + (o)))
void *memset(void *d, int v, size_t n) { uint8_t *p=(uint8_t*)d; for(size_t i=0;i<n;i++) p[i]=(uint8_t)v; return d; }
static RobotControlScheduler sched;
static RobotMotionDiagnosticRing ring;
int main(void) {
    uint32_t ok=0U;
    /* Legacy ordering: scheduler starts before 100 ms of remaining init. */
    if (!RobotControlScheduler_Init(&sched, 100000U, 1000U, 250U)) goto fail;
    if (RobotControlScheduler_Poll(&sched, 200000U) != ROBOT_CONTROL_SCHEDULER_OVERRUN) goto fail;
    if (!sched.fault_latched || sched.missed_deadline_count != 1U) goto fail;
    if (RobotControlScheduler_Poll(&sched, 201000U) != ROBOT_CONTROL_SCHEDULER_OVERRUN) goto fail;
    ok |= 1U;
    /* Corrected ordering: init scheduler only after platform init has completed. */
    if (!RobotControlScheduler_Init(&sched, 200000U, 1000U, 250U)) goto fail;
    if (RobotControlScheduler_Poll(&sched, 200999U) != ROBOT_CONTROL_SCHEDULER_NOT_DUE) goto fail;
    if (RobotControlScheduler_Poll(&sched, 201000U) != ROBOT_CONTROL_SCHEDULER_DUE) goto fail;
    if (RobotControlScheduler_Complete(&sched, 201400U) != ROBOT_CONTROL_SCHEDULER_DUE) goto fail;
    if (RobotControlScheduler_Poll(&sched, 202442U) != ROBOT_CONTROL_SCHEDULER_OVERRUN) goto fail;
    if (sched.missed_deadline_count != 1U || !sched.fault_latched) goto fail;
    if (RobotControlScheduler_Poll(&sched, 203000U) != ROBOT_CONTROL_SCHEDULER_OVERRUN) goto fail;
    ok |= 2U;
    /* Execution-time overrun is distinct from late Poll. */
    if (!RobotControlScheduler_Init(&sched, 0U, 1000U, 250U)) goto fail;
    if (RobotControlScheduler_Poll(&sched, 1000U) != ROBOT_CONTROL_SCHEDULER_DUE) goto fail;
    if (RobotControlScheduler_Complete(&sched, 2001U) != ROBOT_CONTROL_SCHEDULER_OVERRUN) goto fail;
    if (sched.execution_overrun_count != 1U || !sched.fault_latched) goto fail;
    ok |= 4U;
    /* Exercise the production diagnostic ring overflow policy. */
    RobotMotionDiagnosticRing_Init(&ring);
    for (uint32_t i=0U;i<ROBOT_MOTION_DIAG_RING_CAPACITY;i++)
        if (!RobotMotionDiagnosticRing_Push(&ring, i, 0x000AU,
            ROBOT_MOTION_DIAG_SOURCE_WHEEL_ENCODER, 0U, 0U, 0, 0, 0U, 0U)) goto fail;
    if (RobotMotionDiagnosticRing_Push(&ring, 30000000U,
        ROBOT_MOTION_DIAG_EVENT_SCHEDULER_OVERRUN,
        ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP, 0U, 0U, 1, 442, 1U, 0U)) goto fail;
    if (ring.total_drops != 1U || ring.overflow_seen == 0U || ring.count != 128U) goto fail;
    /* The current single ring drops a critical event when telemetry fills it. */
    ok |= 8U;
    MB(0x04)=0xD1A60000U | ok;
    MB(0x08)=sched.missed_deadline_count;
    MB(0x0C)=sched.execution_overrun_count;
    MB(0x10)=ring.total_drops;
    MB(0x14)=ring.count;
    MB(0x18)=ring.overflow_seen;
    for (;;) __asm volatile("wfi");
fail:
    MB(0x04)=0xE1A60001U;
    for (;;) __asm volatile("wfi");
}
