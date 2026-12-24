#include <stdint.h>
#include <stddef.h>
#include "robot_control_scheduler.h"
#include "robot_motion_diagnostic_v1.h"

void *memset(void *dst, int value, size_t count)
{
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0U; i < count; ++i) p[i] = (uint8_t)value;
    return dst;
}

#define MAILBOX ((volatile uint32_t *)0x20000000UL)
#define MARKER_BOOT 0xD1A60001UL
#define MARKER_DONE 0xD1A60002UL
#define MARKER_FAIL 0xD1A6FFFFUL

static RobotMotionDiagnosticRing diagnostic_ring;
static RobotControlScheduler scheduler;
static uint8_t response[ROBOT_MOTION_DIAG_RESPONSE_MAX_SIZE];

int main(void)
{
    uint32_t failures = 0U;
    uint32_t i;
    uint32_t accepted = 0U;
    uint32_t rejected = 0U;
    size_t response_length = 0U;
    RobotMotionDiagnosticRequest request;
    uint32_t scheduler_result;
    uint32_t scheduler_lateness = 0U;

    for (i = 0U; i < 16U; ++i) MAILBOX[i] = 0U;
    MAILBOX[1] = MARKER_BOOT;

    /* Reproduce the CSV scheduler timing: deadline=1000 us, service at 1442 us. */
    if (RobotControlScheduler_Init(&scheduler, 0U, 1000U, 250U) == 0U)
        failures++;
    scheduler_result = (uint32_t)RobotControlScheduler_Poll(&scheduler, 1442U);
    scheduler_lateness = 1442U - scheduler.next_deadline_us;
    if (scheduler_result != ROBOT_CONTROL_SCHEDULER_OVERRUN) failures++;
    if (scheduler.fault_latched != 1U) failures++;
    if (scheduler.missed_deadline_count != 1U) failures++;
    if (scheduler_lateness != 442U) failures++;

    /* Reproduce producer activity before Android RECORDER_START: 183 pushes, no consumer. */
    RobotMotionDiagnosticRing_Init(&diagnostic_ring);
    for (i = 1U; i <= 183U; ++i) {
        if (RobotMotionDiagnosticRing_Push(&diagnostic_ring, i * 1000U,
                ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STATE,
                ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER, 0U,
                0U, 0, 0, 0U, 0U) != 0U)
            accepted++;
        else
            rejected++;
    }
    if (accepted != 128U) failures++;
    if (rejected != 55U) failures++;
    if (diagnostic_ring.count != 128U) failures++;
    if (diagnostic_ring.total_drops != 55U) failures++;
    if (diagnostic_ring.overflow_seen != 1U) failures++;
    if (diagnostic_ring.records[0].record_sequence != 1U) failures++;
    if (diagnostic_ring.records[127].record_sequence != 128U) failures++;
    if (diagnostic_ring.next_sequence != 184U) failures++;

    /* The first Android poll drains the oldest eight records. */
    request.max_records = 8U;
    request.message_id = 1U;
    if (RobotMotionDiagnosticV1_EncodeResponse(&diagnostic_ring, &request,
            1U, response, sizeof(response), &response_length) == 0U)
        failures++;
    if (response_length != (ROBOT_MOTION_HEADER_SIZE + 20U + 8U * 32U))
        failures++;
    if (diagnostic_ring.count != 120U) failures++;

    /* First post-gap event is sequence 184, matching the CSV's 128 -> 184 gap. */
    if (RobotMotionDiagnosticRing_Push(&diagnostic_ring, 184000U,
            ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STATE,
            ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER, 0U,
            0U, 0, 0, 0U, 0U) == 0U)
        failures++;
    if (diagnostic_ring.records[0].record_sequence != 184U) failures++;

    MAILBOX[2] = scheduler_result;
    MAILBOX[3] = scheduler_lateness;
    MAILBOX[4] = scheduler.fault_latched;
    MAILBOX[5] = scheduler.missed_deadline_count;
    MAILBOX[6] = accepted;
    MAILBOX[7] = rejected;
    MAILBOX[8] = diagnostic_ring.total_drops;
    MAILBOX[9] = diagnostic_ring.count;
    MAILBOX[10] = diagnostic_ring.records[0].record_sequence;
    MAILBOX[11] = (uint32_t)response_length;
    MAILBOX[12] = failures;
    MAILBOX[1] = (failures == 0U) ? MARKER_DONE : MARKER_FAIL;
    for (;;) __asm volatile ("wfi");
}
