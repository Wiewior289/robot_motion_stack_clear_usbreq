#include <stdint.h>
#include <stddef.h>
#include "robot_motion_bench.h"
#include "robot_control_link_v1.h"
#include "robot_control_scheduler.h"
#include "robot_motion_diagnostic_v1.h"

/*
 * Renode-only external recorder:
 * STM32F4 model exposes the 256 MiB FSMC bank at 0x60000000.
 * Reserve its first 1 MiB as virtual test memory. No production STM32 object,
 * ring capacity, protocol or linker section is changed.
 */
#define RECORDER_BASE             0x60000000UL
#define RECORDER_HEADER_WORDS     16U
#define RECORDER_RECORD_WORDS     15U
#define RECORDER_RECORD_BYTES     (RECORDER_RECORD_WORDS * 4U)
#define RECORDER_CAPACITY         16384U
#define RECORDER_REQUIRED_BYTES  ((RECORDER_HEADER_WORDS * 4U) + \
                                  (RECORDER_CAPACITY * RECORDER_RECORD_BYTES))
#define RECORDER_MAGIC            0x44524331UL /* DRC1 */
#define RECORDER_VERSION          1U

#define MAILBOX                   ((volatile uint32_t *)0x20000000UL)
#define MARKER_BOOT               0xD1A60001UL
#define MARKER_DONE               0xD1A60002UL
#define MARKER_FAIL               0xD1A6FFFFUL

#define CAPTURE_KIND_DIAGNOSTIC   1U
#define CAPTURE_KIND_SCHED_INIT   2U
#define CAPTURE_KIND_SCHED_POLL   3U
#define CAPTURE_KIND_SCHED_DONE   4U

#define EVENT_SCHEDULER_OVERRUN   0x001AU
#define EVENT_SCHEDULER_INIT      0xFF00U
#define EVENT_SCHEDULER_POLL      0xFF01U
#define EVENT_SCHEDULER_COMPLETE  0xFF02U
#define SOURCE_RENODE_SCHEDULER   0xFEU

typedef char recorder_must_fit_fsmc_bank[
    (RECORDER_REQUIRED_BYTES <= 0x00100000UL) ? 1 : -1];

typedef struct
{
    uint32_t capture_index;
    uint32_t kind;
    uint32_t record_sequence;
    uint32_t timestamp_us;
    uint32_t event_word; /* event_code[15:0], source_id[23:16], flags[31:24] */
    uint32_t command_id;
    uint32_t arg0;
    uint32_t arg1;
    uint32_t arg2;
    uint32_t arg3;
    uint32_t ring_count_before;
    uint32_t ring_drops_before;
    uint32_t operation_result;
    uint32_t ring_count_after;
    uint32_t ring_drops_after;
} RenodeCaptureRecord;

typedef char capture_record_must_be_60_bytes[
    (sizeof(RenodeCaptureRecord) == RECORDER_RECORD_BYTES) ? 1 : -1];

static volatile uint32_t * const recorder =
    (volatile uint32_t *)RECORDER_BASE;
static RobotMotionBench motion_bench;
static RobotControlScheduler motion_scheduler;
static uint32_t test_clock_us;
static uint32_t internal_failures;

void *memset(void *dst, int value, size_t count)
{
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0U; i < count; ++i) p[i] = (uint8_t)value;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t count)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    size_t i;
    for (i = 0U; i < count; ++i) d[i] = s[i];
    return dst;
}

void *memmove(void *dst, const void *src, size_t count)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    size_t i;
    if (d < s) {
        for (i = 0U; i < count; ++i) d[i] = s[i];
    } else if (d > s) {
        for (i = count; i > 0U; --i) d[i - 1U] = s[i - 1U];
    }
    return dst;
}

int memcmp(const void *left, const void *right, size_t count)
{
    const uint8_t *a = (const uint8_t *)left;
    const uint8_t *b = (const uint8_t *)right;
    size_t i;
    for (i = 0U; i < count; ++i) {
        if (a[i] != b[i]) return (a[i] < b[i]) ? -1 : 1;
    }
    return 0;
}

static void recorder_init(void)
{
    uint32_t i;
    for (i = 0U; i < RECORDER_HEADER_WORDS; ++i) recorder[i] = 0U;
    recorder[0] = RECORDER_MAGIC;
    recorder[1] = RECORDER_VERSION;
    recorder[2] = RECORDER_CAPACITY;
    recorder[3] = RECORDER_RECORD_BYTES;
}

static uint32_t capture_event_word(uint16_t event_code,
                                   uint8_t source_id,
                                   uint8_t event_flags)
{
    return (uint32_t)event_code |
           ((uint32_t)source_id << 16U) |
           ((uint32_t)event_flags << 24U);
}

static void recorder_append(uint32_t kind,
                            uint32_t sequence,
                            uint32_t timestamp_us,
                            uint32_t event_word,
                            uint32_t command_id,
                            uint32_t arg0,
                            uint32_t arg1,
                            uint32_t arg2,
                            uint32_t arg3,
                            uint32_t ring_count_before,
                            uint32_t ring_drops_before,
                            uint32_t operation_result,
                            uint32_t ring_count_after,
                            uint32_t ring_drops_after)
{
    uint32_t index = recorder[4];
    volatile uint32_t *record_words;
    uint32_t offset;

    if (index >= RECORDER_CAPACITY) {
        recorder[5] = recorder[5] + 1U;
        return;
    }

    offset = RECORDER_HEADER_WORDS + (index * RECORDER_RECORD_WORDS);
    record_words = recorder + offset;
    record_words[0] = index;
    record_words[1] = kind;
    record_words[2] = sequence;
    record_words[3] = timestamp_us;
    record_words[4] = event_word;
    record_words[5] = command_id;
    record_words[6] = arg0;
    record_words[7] = arg1;
    record_words[8] = arg2;
    record_words[9] = arg3;
    record_words[10] = ring_count_before;
    record_words[11] = ring_drops_before;
    record_words[12] = operation_result;
    record_words[13] = ring_count_after;
    record_words[14] = ring_drops_after;

    /* Count is published last, after all fifteen words are written. */
    recorder[4] = index + 1U;
}

uint8_t __real_RobotMotionDiagnosticRing_Push(
    RobotMotionDiagnosticRing *ring, uint32_t timestamp_us,
    uint16_t event_code, uint8_t source_id, uint8_t event_flags,
    uint32_t command_id, int32_t arg0, int32_t arg1,
    uint32_t arg2, uint32_t arg3);

uint8_t __wrap_RobotMotionDiagnosticRing_Push(
    RobotMotionDiagnosticRing *ring, uint32_t timestamp_us,
    uint16_t event_code, uint8_t source_id, uint8_t event_flags,
    uint32_t command_id, int32_t arg0, int32_t arg1,
    uint32_t arg2, uint32_t arg3)
{
    uint32_t sequence = (ring != NULL) ? ring->next_sequence : 0U;
    uint32_t count_before = (ring != NULL) ? ring->count : 0U;
    uint32_t drops_before = (ring != NULL) ? ring->total_drops : 0U;
    uint8_t accepted = __real_RobotMotionDiagnosticRing_Push(
        ring, timestamp_us, event_code, source_id, event_flags,
        command_id, arg0, arg1, arg2, arg3);
    uint32_t count_after = (ring != NULL) ? ring->count : 0U;
    uint32_t drops_after = (ring != NULL) ? ring->total_drops : 0U;

    recorder[6] = recorder[6] + 1U;
    if (accepted != 0U) recorder[7] = recorder[7] + 1U;
    else recorder[8] = recorder[8] + 1U;
    if (recorder[11] == 0U) recorder[11] = sequence;
    recorder[12] = sequence;

    recorder_append(CAPTURE_KIND_DIAGNOSTIC, sequence, timestamp_us,
        capture_event_word(event_code, source_id, event_flags),
        command_id, (uint32_t)arg0, (uint32_t)arg1, arg2, arg3,
        count_before, drops_before, accepted, count_after, drops_after);
    return accepted;
}

uint8_t __real_RobotControlScheduler_Init(
    RobotControlScheduler *scheduler, uint32_t now_us,
    uint32_t period_us, uint32_t max_start_lateness_us);

uint8_t __wrap_RobotControlScheduler_Init(
    RobotControlScheduler *scheduler, uint32_t now_us,
    uint32_t period_us, uint32_t max_start_lateness_us)
{
    uint8_t result = __real_RobotControlScheduler_Init(
        scheduler, now_us, period_us, max_start_lateness_us);
    recorder[9] = recorder[9] + 1U;
    recorder_append(CAPTURE_KIND_SCHED_INIT, 0U, now_us,
        capture_event_word(EVENT_SCHEDULER_INIT, SOURCE_RENODE_SCHEDULER, result),
        0U, period_us, max_start_lateness_us, 0U, 0U,
        0U, 0U, result, 0U, 0U);
    return result;
}

RobotControlSchedulerResult __real_RobotControlScheduler_Poll(
    RobotControlScheduler *scheduler, uint32_t now_us);

RobotControlSchedulerResult __wrap_RobotControlScheduler_Poll(
    RobotControlScheduler *scheduler, uint32_t now_us)
{
    uint32_t deadline_before = (scheduler != NULL) ?
        scheduler->next_deadline_us : 0U;
    RobotControlSchedulerResult result =
        __real_RobotControlScheduler_Poll(scheduler, now_us);
    uint32_t missed = (scheduler != NULL) ?
        scheduler->missed_deadline_count : 0U;
    uint32_t fault = (scheduler != NULL) ?
        scheduler->fault_latched : 0U;
    int32_t lateness = (int32_t)(now_us - deadline_before);

    recorder[10] = recorder[10] + 1U;
    recorder_append(CAPTURE_KIND_SCHED_POLL, 0U, now_us,
        capture_event_word(EVENT_SCHEDULER_POLL, SOURCE_RENODE_SCHEDULER,
                           (uint8_t)result),
        0U, deadline_before, (uint32_t)lateness, missed, fault,
        0U, 0U, (uint32_t)result, 0U, 0U);
    return result;
}

RobotControlSchedulerResult __real_RobotControlScheduler_Complete(
    RobotControlScheduler *scheduler, uint32_t now_us);

RobotControlSchedulerResult __wrap_RobotControlScheduler_Complete(
    RobotControlScheduler *scheduler, uint32_t now_us)
{
    uint32_t started = (scheduler != NULL) ?
        scheduler->cycle_started_us : 0U;
    uint32_t duration = (uint32_t)(now_us - started);
    RobotControlSchedulerResult result =
        __real_RobotControlScheduler_Complete(scheduler, now_us);
    uint32_t overruns = (scheduler != NULL) ?
        scheduler->execution_overrun_count : 0U;
    uint32_t fault = (scheduler != NULL) ?
        scheduler->fault_latched : 0U;

    recorder[13] = recorder[13] + 1U;
    recorder_append(CAPTURE_KIND_SCHED_DONE, 0U, now_us,
        capture_event_word(EVENT_SCHEDULER_COMPLETE, SOURCE_RENODE_SCHEDULER,
                           (uint8_t)result),
        0U, started, duration, overruns, fault,
        0U, 0U, (uint32_t)result, 0U, 0U);
    return result;
}

typedef struct {
    uint32_t now_us;
} TestClock;

static uint32_t test_clock(void *context)
{
    return ((TestClock *)context)->now_us;
}

static uint8_t test_led(void *context, uint8_t action)
{
    (void)context;
    (void)action;
    return 1U;
}

static void make_czar_request(CzarRequest *request,
                              uint32_t session_id,
                              uint32_t sequence,
                              uint8_t *payload,
                              size_t payload_length,
                              uint32_t rx_timestamp_us)
{
    (void)memset(request, 0, sizeof(*request));
    request->version = CZAR_VERSION;
    request->type = CZAR_TYPE_REQUEST;
    request->session_id = session_id;
    request->sequence = sequence;
    request->android_tx_ns = (uint64_t)rx_timestamp_us * 1000ULL;
    request->payload = payload;
    request->payload_len = (uint16_t)payload_length;
    request->status = CZAR_STATUS_OK;
}

static uint8_t submit_bench_request(uint32_t session_id,
                                    uint32_t sequence,
                                    uint8_t *payload,
                                    size_t payload_length,
                                    uint32_t timestamp_us,
                                    uint16_t *response_length,
                                    uint8_t *response_type)
{
    CzarRequest request;
    const CzarRequest *response_request = NULL;
    const uint8_t *response_payload = NULL;
    TestClock clock_context;
    uint16_t length = 0U;

    make_czar_request(&request, session_id, sequence, payload,
                      payload_length, timestamp_us);
    if (RobotMotionBench_Accept(&motion_bench, &request, timestamp_us) == 0U)
        return 0U;

    clock_context.now_us = timestamp_us;
    if (RobotMotionBench_Process(&motion_bench, test_clock,
                                test_led, &clock_context) == 0U)
        return 0U;
    if (RobotMotionBench_GetResponse(&motion_bench, &response_request,
                                     &response_payload, &length) == 0U)
        return 0U;
    if ((response_request == NULL) || (response_payload == NULL) ||
        (response_request->status != CZAR_STATUS_OK))
        return 0U;

    if (response_length != NULL) *response_length = length;
    if (response_type != NULL) *response_type = response_payload[1U];
    RobotMotionBench_Complete(&motion_bench);
    return 1U;
}

static uint8_t submit_heartbeat(uint32_t session_id,
                                uint32_t czar_sequence,
                                uint32_t message_id,
                                uint32_t heartbeat_counter,
                                uint32_t timestamp_us)
{
    RobotControlHeartbeat heartbeat;
    uint8_t payload[ROBOT_MOTION_HEADER_SIZE + ROBOT_CONTROL_HEARTBEAT_BODY_SIZE];
    size_t payload_length = 0U;
    uint16_t response_length = 0U;
    uint8_t response_type = 0U;

    (void)memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = message_id;
    heartbeat.heartbeat_counter = heartbeat_counter;
    if (RobotControlLinkV1_EncodeHeartbeat(
            &heartbeat, payload, sizeof(payload), &payload_length) !=
        ROBOT_MOTION_STATUS_OK)
        return 0U;
    return submit_bench_request(session_id, czar_sequence, payload,
                                payload_length, timestamp_us,
                                &response_length, &response_type);
}

static uint8_t submit_motion_command(uint32_t session_id,
                                     uint32_t czar_sequence,
                                     uint32_t message_id,
                                     uint32_t timestamp_us)
{
    RobotControlMotionCommand command;
    uint8_t payload[ROBOT_MOTION_HEADER_SIZE +
                    ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE];
    size_t payload_length = 0U;
    uint16_t response_length = 0U;
    uint8_t response_type = 0U;

    (void)memset(&command, 0, sizeof(command));
    command.message_id = message_id;
    command.command_id = 0xC0FFEEU;
    command.command_code = ROBOT_CONTROL_COMMAND_SET_MOTION;
    command.valid_for_ms = 250U;
    command.linear_velocity_mm_s = 100;
    command.angular_velocity_mrad_s = 0;
    if (RobotControlLinkV1_EncodeMotionCommand(
            &command, payload, sizeof(payload), &payload_length) !=
        ROBOT_MOTION_STATUS_OK)
        return 0U;
    return submit_bench_request(session_id, czar_sequence, payload,
                                payload_length, timestamp_us,
                                &response_length, &response_type);
}

static uint8_t submit_diagnostic_poll(uint32_t session_id,
                                      uint32_t czar_sequence,
                                      uint32_t message_id,
                                      uint32_t timestamp_us,
                                      uint16_t *response_length)
{
    uint8_t payload[ROBOT_MOTION_HEADER_SIZE +
                    ROBOT_MOTION_DIAG_REQUEST_BODY_SIZE] = {0};
    uint16_t length = 0U;
    uint8_t response_type = 0U;

    payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    payload[1] = ROBOT_MOTION_DIAG_TYPE_REQUEST;
    payload[4] = ROBOT_MOTION_DIAG_REQUEST_BODY_SIZE;
    payload[8] = (uint8_t)message_id;
    payload[9] = (uint8_t)(message_id >> 8U);
    payload[10] = (uint8_t)(message_id >> 16U);
    payload[11] = (uint8_t)(message_id >> 24U);
    payload[12] = 8U;

    if (submit_bench_request(session_id, czar_sequence, payload,
            sizeof(payload), timestamp_us, &length, &response_type) == 0U)
        return 0U;
    if (response_type != ROBOT_MOTION_DIAG_TYPE_RESPONSE) return 0U;
    if (response_length != NULL) *response_length = length;
    return 1U;
}

static uint8_t recorder_validate(uint32_t expected_diag_calls)
{
    uint32_t i;
    uint32_t diagnostic_rows = 0U;
    uint32_t accepted_rows = 0U;
    uint32_t dropped_rows = 0U;
    uint32_t first_sequence = 0U;
    uint32_t last_sequence = 0U;
    uint32_t saw_session_change = 0U;
    uint32_t saw_heartbeat = 0U;
    uint32_t saw_motion_result = 0U;
    uint32_t saw_scheduler_overrun = 0U;
    uint32_t bad_overflow_range = 0U;

    for (i = 0U; i < recorder[4]; ++i) {
        volatile uint32_t *r = recorder + RECORDER_HEADER_WORDS +
                               (i * RECORDER_RECORD_WORDS);
        uint32_t kind = r[1];
        if (kind == CAPTURE_KIND_DIAGNOSTIC) {
            uint32_t seq = r[2];
            uint32_t event_word = r[4];
            uint32_t event_code = event_word & 0xFFFFU;
            uint32_t outcome = r[12];
            diagnostic_rows++;
            if (first_sequence == 0U) first_sequence = seq;
            last_sequence = seq;
            if (outcome != 0U) accepted_rows++;
            else dropped_rows++;
            if ((seq >= 129U) && (seq <= 183U) && (outcome != 0U))
                bad_overflow_range++;
            if ((seq == 184U) && (outcome != 0U) &&
                (event_code == EVENT_SCHEDULER_OVERRUN) &&
                (r[6] == 1U) && (r[7] == 442U) &&
                (r[8] == 1U) && (r[9] == 0U))
                saw_scheduler_overrun = 1U;
            if (event_code == ROBOT_MOTION_DIAG_EVENT_SESSION_CHANGE)
                saw_session_change = 1U;
            if (event_code == ROBOT_MOTION_DIAG_EVENT_HEARTBEAT_STATE)
                saw_heartbeat = 1U;
            if (event_code == ROBOT_MOTION_DIAG_EVENT_MOTION_COMMAND_RESULT)
                saw_motion_result = 1U;
        }
    }

    if (diagnostic_rows != expected_diag_calls) internal_failures++;
    if (accepted_rows != 129U) internal_failures++;
    if (dropped_rows != 55U) internal_failures++;
    if ((first_sequence != 1U) || (last_sequence != 184U))
        internal_failures++;
    if (bad_overflow_range != 0U) internal_failures++;
    if (saw_session_change == 0U) internal_failures++;
    if (saw_heartbeat == 0U) internal_failures++;
    if (saw_motion_result == 0U) internal_failures++;
    if (saw_scheduler_overrun == 0U) internal_failures++;
    return (internal_failures == 0U) ? 1U : 0U;
}

int main(void)
{
    uint32_t i;
    uint32_t failures = 0U;
    uint32_t expected_sequence;
    uint16_t diagnostic_response_length = 0U;
    uint8_t motion_payload[32];
    size_t motion_payload_length = 0U;
    RobotControlSchedulerResult scheduler_result;
    uint32_t scheduler_lateness;
    uint32_t capture_count;

    for (i = 0U; i < 32U; ++i) MAILBOX[i] = 0U;
    MAILBOX[1] = MARKER_BOOT;
    recorder_init();

    RobotMotionBench_Init(&motion_bench);

    /* Exercise real RobotMotionBench request processing and its internal Push sites. */
    if (submit_heartbeat(0x11223344U, 1U, 1U, 1U, 1000U) == 0U)
        failures++;
    if (submit_heartbeat(0x55667788U, 2U, 2U, 2U, 2000U) == 0U)
        failures++; /* emits SESSION_CHANGE and HEARTBEAT_STATE */
    if (submit_motion_command(0x55667788U, 3U, 3U, 3000U) == 0U)
        failures++; /* emits MOTION_COMMAND_RESULT through production bench code */

    /*
     * Reproduce the physical CSV's pre-recorder burst. Keep using the public
     * production bench diagnostic API. The linker wrapper also catches the
     * direct Ring_Push calls made internally by robot_motion_bench.c.
     */
    while (motion_bench.diagnostic_ring.next_sequence <= 183U) {
        uint32_t seq = motion_bench.diagnostic_ring.next_sequence;
        uint16_t event_code;
        uint8_t source_id;
        if ((seq % 3U) == 0U) {
            event_code = ROBOT_MOTION_DIAG_EVENT_WHEEL_FEEDBACK;
            source_id = ROBOT_MOTION_DIAG_SOURCE_WHEEL_ENCODER;
        } else if ((seq % 3U) == 1U) {
            event_code = ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STATE;
            source_id = ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER;
        } else {
            event_code = ROBOT_MOTION_DIAG_EVENT_PWM_REGISTER_SNAPSHOT;
            source_id = ROBOT_MOTION_DIAG_SOURCE_STM32_TIMER_GPIO;
        }
        (void)RobotMotionBench_DiagnosticPush(&motion_bench,
            1000000U + (seq * 1000U), event_code, source_id, 0U,
            0xC0FFEEU, (int32_t)seq, (int32_t)(seq & 0xFFU),
            seq + 1U, seq + 2U);
    }

    if (motion_bench.diagnostic_ring.next_sequence != 184U) failures++;
    if (motion_bench.diagnostic_ring.count != 128U) failures++;
    if (motion_bench.diagnostic_ring.total_drops != 55U) failures++;
    if (motion_bench.diagnostic_ring.overflow_seen != 1U) failures++;

    /* Android's first real V1 diagnostic request drains eight oldest records. */
    if (submit_diagnostic_poll(0x55667788U, 4U, 4U, 2000000U,
                               &diagnostic_response_length) == 0U)
        failures++;
    if (diagnostic_response_length !=
        (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE +
         8U * ROBOT_MOTION_DIAG_RECORD_SIZE))
        failures++;
    if (motion_bench.diagnostic_ring.count != 120U) failures++;

    /* Real production scheduler: one healthy cycle, then the CSV's 442 us late Poll. */
    if (RobotControlScheduler_Init(&motion_scheduler, 30197003U,
            1000U, 250U) == 0U)
        failures++;
    if (RobotControlScheduler_Poll(&motion_scheduler, 30198003U) !=
        ROBOT_CONTROL_SCHEDULER_DUE)
        failures++;
    if (RobotControlScheduler_Complete(&motion_scheduler, 30198103U) !=
        ROBOT_CONTROL_SCHEDULER_DUE)
        failures++;
    scheduler_result = RobotControlScheduler_Poll(&motion_scheduler, 30199445U);
    scheduler_lateness = 30199445U - 30199003U;
    if (scheduler_result != ROBOT_CONTROL_SCHEDULER_OVERRUN) failures++;
    if (motion_scheduler.fault_latched != 1U) failures++;
    if (motion_scheduler.missed_deadline_count != 1U) failures++;
    if (scheduler_lateness != 442U) failures++;

    /* The production application emits 0x1A after a Poll-stage scheduler fault. */
    if (RobotMotionBench_DiagnosticPush(&motion_bench, 30199445U,
            EVENT_SCHEDULER_OVERRUN, ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP,
            0U, motion_bench.control_dispatcher.active_command_id,
            1, 442, motion_scheduler.missed_deadline_count,
            motion_scheduler.execution_overrun_count) == 0U)
        failures++;
    if (motion_bench.diagnostic_ring.next_sequence != 185U) failures++;
    if (motion_bench.diagnostic_ring.count != 121U) failures++;
    if (motion_bench.diagnostic_ring.records[0].record_sequence != 184U)
        failures++;

    if (recorder_validate(184U) == 0U) failures++;
    if (recorder[4] != 188U) failures++;
    if (recorder[5] != 0U) failures++;

    capture_count = recorder[4];
    MAILBOX[2] = (uint32_t)scheduler_result;
    MAILBOX[3] = scheduler_lateness;
    MAILBOX[4] = motion_scheduler.fault_latched;
    MAILBOX[5] = motion_scheduler.missed_deadline_count;
    MAILBOX[6] = motion_bench.diagnostic_ring.count;
    MAILBOX[7] = motion_bench.diagnostic_ring.total_drops;
    MAILBOX[8] = motion_bench.diagnostic_ring.next_sequence;
    MAILBOX[9] = capture_count;
    MAILBOX[10] = recorder[6];
    MAILBOX[11] = recorder[7];
    MAILBOX[12] = recorder[8];
    MAILBOX[13] = recorder[5];
    MAILBOX[14] = recorder[11];
    MAILBOX[15] = recorder[12];
    MAILBOX[16] = diagnostic_response_length;
    MAILBOX[17] = failures + internal_failures;
    MAILBOX[18] = recorder[9];
    MAILBOX[19] = recorder[10];
    MAILBOX[20] = recorder[13];

    MAILBOX[1] = ((failures + internal_failures) == 0U) ?
                 MARKER_DONE : MARKER_FAIL;
    for (;;) __asm volatile ("wfi");
}
