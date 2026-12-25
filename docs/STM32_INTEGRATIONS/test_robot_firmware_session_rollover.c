#include "robot_firmware_app.h"
#include "robot_application_router.h"
#include "robot_control_link_v1.h"
#include "czar_protocol.h"
#include "tim.h"
#include "usbd_cdc_if.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define SESSION_A 0xA1100001UL
#define SESSION_B 0xB2200002UL
#define SESSION_C 0xC3300003UL

TIM_TypeDef g_tim2_instance;

static uint8_t pending_rx_bytes[256];
static uint16_t pending_rx_length;

typedef struct
{
    uint8_t stopped;
    uint32_t apply_count;
    uint32_t stop_count;
    int32_t last_linear;
    int32_t last_angular;
} FakePlatform;

static uint32_t tx_count;

uint8_t CDC_Transmit_FS(uint8_t *buffer, uint16_t length)
{
    assert(buffer != NULL);
    assert(length > 0U);
    tx_count++;
    return USBD_OK;
}

uint8_t CDC_TxReady(void)
{
    return 1U;
}

uint16_t CDC_Read(uint8_t *buffer, uint16_t capacity)
{
    uint16_t length = pending_rx_length;
    if (length == 0U)
        return 0U;
    assert(buffer != NULL);
    assert(length <= capacity);
    (void)memcpy(buffer, pending_rx_bytes, length);
    pending_rx_length = 0U;
    return length;
}

uint8_t CDC_TakeRxOverflow(void)
{
    return 0U;
}

static RobotMotionPlatformResult fake_read(
    void *context, RobotMotionPlatformFeedback *out)
{
    FakePlatform *fake = (FakePlatform *)context;
    (void)memset(out, 0, sizeof(*out));
    out->feedback_valid = 1U;
    out->platform_ready = 1U;
    out->interlocks_ok = 1U;
    out->stopped = fake->stopped;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult fake_apply(
    void *context, int32_t linear, int32_t angular)
{
    FakePlatform *fake = (FakePlatform *)context;
    fake->apply_count++;
    fake->last_linear = linear;
    fake->last_angular = angular;
    fake->stopped = 0U;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult fake_stop(void *context)
{
    FakePlatform *fake = (FakePlatform *)context;
    /* Do not fake physical stop confirmation; the test controls feedback. */
    fake->stop_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}

static const RobotMotionPlatformOps fake_ops = {
    fake_read,
    fake_apply,
    fake_stop
};

static void put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static size_t make_czar_frame(
    uint8_t *frame, uint32_t session_id, uint32_t sequence,
    const uint8_t *payload, uint16_t payload_length)
{
    size_t total = CZAR_REQUEST_HEADER_SIZE +
                   (size_t)payload_length + CZAR_CRC_SIZE;
    assert(frame != NULL);
    assert(payload != NULL);
    (void)memset(frame, 0, total);
    frame[0] = 0x43U;
    frame[1] = 0x5AU;
    frame[2] = 0x41U;
    frame[3] = 0x52U;
    frame[4] = CZAR_VERSION;
    frame[5] = CZAR_TYPE_REQUEST;
    put_u32(frame + 6U, session_id);
    put_u32(frame + 10U, sequence);
    put_u16(frame + 14U, payload_length);
    (void)memcpy(frame + CZAR_REQUEST_HEADER_SIZE,
                 payload, payload_length);
    put_u32(frame + CZAR_REQUEST_HEADER_SIZE + payload_length,
            Czar_Crc32(frame + 4U, 20U + payload_length));
    return total;
}

static void queue_frame(uint32_t session_id, uint32_t sequence,
                        const uint8_t *payload, size_t payload_length,
                        uint32_t now_us)
{
    size_t frame_length;
    assert(pending_rx_length == 0U);
    assert(payload_length <= ROBOT_MOTION_MAX_MESSAGE_SIZE);
    frame_length = make_czar_frame(pending_rx_bytes, session_id, sequence,
                                   payload, (uint16_t)payload_length);
    assert(frame_length <= sizeof(pending_rx_bytes));
    pending_rx_length = (uint16_t)frame_length;
    g_tim2_instance.CNT = now_us;
}

static void service_at(uint32_t now_us);

static void feed_ack(uint32_t session_id, uint32_t sequence, uint32_t now_us)
{
    static const uint8_t ack_payload[4] = {0xFFU, 0x41U, 0x43U, 0x4BU};
    queue_frame(session_id, sequence, ack_payload,
                sizeof(ack_payload), now_us);
    service_at(now_us);
}

static void service_at(uint32_t now_us)
{
    g_tim2_instance.CNT = now_us;
    RobotFirmwareApp_Service();
}

static size_t make_heartbeat(uint8_t *payload,
                             uint32_t message_id,
                             uint32_t counter)
{
    RobotControlHeartbeat heartbeat;
    size_t length = 0U;
    (void)memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = message_id;
    heartbeat.heartbeat_counter = counter;
    assert(RobotControlLinkV1_EncodeHeartbeat(
        &heartbeat, payload, ROBOT_MOTION_MAX_MESSAGE_SIZE,
        &length) == ROBOT_MOTION_STATUS_OK);
    return length;
}

static size_t make_motion(uint8_t *payload, uint32_t message_id,
                          uint32_t command_id, uint8_t command_code)
{
    RobotControlMotionCommand command;
    size_t length = 0U;
    (void)memset(&command, 0, sizeof(command));
    command.message_id = message_id;
    command.command_id = command_id;
    command.command_code = command_code;
    if (command_code == ROBOT_CONTROL_COMMAND_SET_MOTION)
    {
        command.linear_velocity_mm_s = 80;
        command.angular_velocity_mrad_s = -40;
        command.valid_for_ms = 250U;
    }
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &command, payload, ROBOT_MOTION_MAX_MESSAGE_SIZE,
        &length) == ROBOT_MOTION_STATUS_OK);
    return length;
}

static size_t make_bench_arm(uint8_t *payload,
                             uint32_t message_id,
                             uint32_t request_id)
{
    (void)memset(payload, 0, 20U);
    payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    payload[1] = ROBOT_APPLICATION_TYPE_BENCH_CONTROL_COMMAND;
    put_u16(payload + 4U, 8U);
    put_u32(payload + 8U, message_id);
    put_u32(payload + 12U, request_id);
    payload[16U] = 1U; /* ARM */
    return 20U;
}

static void test_imu_processing_waits_for_scheduler_slack(void)
{
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE] = {
        ROBOT_MOTION_SCHEMA_VERSION, ROBOT_MOTION_TYPE_IMU_BATCH
    };
    uint32_t tx_before;

    (void)memset(&fake, 0, sizeof(fake));
    fake.stopped = 1U;
    g_tim2_instance.CNT = 0U;
    pending_rx_length = 0U;
    tx_count = 0U;
    assert(RobotFirmwareApp_HostTestInit(&fake_ops, &fake) == 1U);

    /* Establish the next fixed-phase deadline at 2 ms. */
    service_at(1000U);
    tx_before = tx_count;

    /* Only exactly the 250 us guard remains: retain, do not process, IMU. */
    queue_frame(SESSION_A, 1U, payload, sizeof(payload), 1750U);
    service_at(1750U);
    assert(tx_count == tx_before);

    /* The next control tick completes; detector work now has safe slack. */
    service_at(2000U);
    assert(tx_count == (tx_before + 1U));
}

static void test_scheduler_fault_lockout_and_stop_maintenance(void)
{
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    (void)memset(&fake, 0, sizeof(fake));
    fake.stopped = 0U;
    g_tim2_instance.CNT = 0U;
    pending_rx_length = 0U;
    tx_count = 0U;
    assert(RobotFirmwareApp_HostTestInit(&fake_ops, &fake) == 1U);

    length = make_heartbeat(payload, 1U, 1U);
    queue_frame(SESSION_A, 1U, payload, length, 900U);
    service_at(1000U);
    feed_ack(SESSION_A, 1U, 1050U);

    length = make_bench_arm(payload, 2U, 0xA201U);
    queue_frame(SESSION_A, 2U, payload, length, 1900U);
    service_at(2000U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 1U);
    feed_ack(SESSION_A, 2U, 2050U);

    length = make_motion(payload, 3U, 0xA202U,
                         ROBOT_CONTROL_COMMAND_SET_MOTION);
    queue_frame(SESSION_A, 3U, payload, length, 2900U);
    service_at(3000U);
    feed_ack(SESSION_A, 3U, 3050U);
    service_at(4000U);
    assert(fake.apply_count == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_MOVING);

    /* 251 us late against the 250 us limit permanently latches scheduler fault. */
    service_at(5251U);
    assert(RobotFirmwareApp_HostTestGetSchedulerFaultLatched() == 1U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(fake.stop_count == 1U);
    assert(fake.apply_count == 1U);

    /* P0 STOP remains accepted while normal motion readiness is revoked. */
    length = make_motion(payload, 4U, 0xA203U,
                         ROBOT_CONTROL_COMMAND_STOP);
    queue_frame(SESSION_A, 4U, payload, length, 5900U);
    service_at(6000U);
    assert(RobotFirmwareApp_HostTestGetStopSlotValid() == 1U);
    feed_ack(SESSION_A, 4U, 6050U);

    service_at(6251U);
    assert(RobotFirmwareApp_HostTestGetStopSlotValid() == 0U);
    assert(RobotFirmwareApp_HostTestGetSchedulerFaultLatched() == 1U);
    assert(fake.apply_count == 1U);

    fake.stopped = 1U;
    service_at(7251U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(RobotFirmwareApp_HostTestGetStopActive() == 0U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 0U);
    assert(RobotFirmwareApp_HostTestGetSchedulerFaultLatched() == 1U);

    /* Existing protocol reason 2 reports FAULT_LATCHED; no hidden re-arm. */
    length = make_bench_arm(payload, 5U, 0xA204U);
    queue_frame(SESSION_A, 5U, payload, length, 7900U);
    service_at(8000U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(RobotFirmwareApp_HostTestGetSchedulerFaultLatched() == 1U);
    assert(RobotFirmwareApp_HostTestGetLastArmResultReason() ==
           ROBOT_MOTION_ARM_REASON_FAULT_LATCHED);
    assert(fake.apply_count == 1U);
    feed_ack(SESSION_A, 5U, 8050U);
}

static void test_firmware_service_session_rollover(void)
{
    FakePlatform fake;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t length;

    (void)memset(&fake, 0, sizeof(fake));
    fake.stopped = 0U; /* Exercise the boot-only supervised bench exception. */
    g_tim2_instance.CNT = 0U;
    pending_rx_length = 0U;
    tx_count = 0U;

    assert(RobotFirmwareApp_HostTestInit(&fake_ops, &fake) == 1U);

    /* Initial session heartbeat establishes liveness but never arms. */
    length = make_heartbeat(payload, 1U, 1U);
    queue_frame(SESSION_A, 1U, payload, length, 900U);
    service_at(1000U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    feed_ack(SESSION_A, 1U, 1050U);

    /* The initial boot-only exception permits the first explicit ARM. */
    length = make_bench_arm(payload, 2U, 0xA001U);
    queue_frame(SESSION_A, 2U, payload, length, 1900U);
    service_at(2000U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_READY);
    assert(RobotFirmwareApp_HostTestGetRelayPermit() == 1U);
    feed_ack(SESSION_A, 2U, 2050U);

    /* First bounded motion request. */
    length = make_motion(payload, 3U, 0xA101U,
                         ROBOT_CONTROL_COMMAND_SET_MOTION);
    queue_frame(SESSION_A, 3U, payload, length, 2900U);
    service_at(3000U);
    feed_ack(SESSION_A, 3U, 3050U);
    service_at(4000U);
    assert(fake.apply_count == 1U);
    assert(fake.last_linear == 80);
    assert(fake.last_angular == -40);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_MOVING);

    /*
     * P0 STOP is not DISARM. It must stop locally, retain ARM authority and
     * permit a fresh motion command after feedback-qualified STOPPED.
     */
    length = make_motion(payload, 4U, 0xA102U,
                         ROBOT_CONTROL_COMMAND_STOP);
    queue_frame(SESSION_A, 4U, payload, length, 4900U);
    service_at(5000U);
    feed_ack(SESSION_A, 4U, 5050U);

    service_at(6000U);
    assert(fake.stop_count == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(RobotFirmwareApp_HostTestIsArmed() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 1U);

    fake.stopped = 1U;
    service_at(7000U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPED);
    assert(RobotFirmwareApp_HostTestIsArmed() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 1U);

    /* A fresh command runs without another BENCH_CONTROL ARM. */
    length = make_motion(payload, 5U, 0xA103U,
                         ROBOT_CONTROL_COMMAND_SET_MOTION);
    queue_frame(SESSION_A, 5U, payload, length, 7900U);
    service_at(8000U);
    feed_ack(SESSION_A, 5U, 8050U);
    service_at(9000U);
    assert(fake.apply_count == 2U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_MOVING);

    /*
     * The first packet in session B arrives while the controller is MOVING.
     * RX is consumed after this call's scheduler tick, as in production.
     * The session-change flag is therefore handled on the next 1 ms tick.
     */
    length = make_heartbeat(payload, 6U, 1U);
    queue_frame(SESSION_B, 1U, payload, length, 9900U);
    service_at(10000U);
    assert(RobotFirmwareApp_HostTestGetSessionChangePending() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_MOVING);
    feed_ack(SESSION_B, 1U, 10050U);

    service_at(11000U);
    assert(RobotFirmwareApp_HostTestGetSessionChangePending() == 0U);
    assert(fake.stop_count == 2U);
    assert(RobotFirmwareApp_HostTestGetStopActive() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 0U);
    assert(fake.apply_count == 2U);
    /* Session rollover does not itself revoke the bench relay permit. */
    assert(RobotFirmwareApp_HostTestGetRelayPermit() == 1U);

    /* A new-session ARM request cannot restore authority during local STOP. */
    length = make_bench_arm(payload, 7U, 0xB001U);
    queue_frame(SESSION_B, 2U, payload, length, 11900U);
    service_at(12000U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 0U);
    assert(fake.stop_count == 2U);
    feed_ack(SESSION_B, 2U, 12050U);

    /*
     * A priority STOP is queued while the session-change stop is active.
     * The next service call consumes P0 before parsing a new CZAR session.
     */
    length = make_motion(payload, 8U, 0xB102U,
                         ROBOT_CONTROL_COMMAND_STOP);
    queue_frame(SESSION_B, 3U, payload, length, 12900U);
    service_at(13000U);
    assert(RobotFirmwareApp_HostTestGetStopSlotValid() == 1U);
    assert(RobotFirmwareApp_HostTestGetStopActive() == 1U);
    assert(fake.stop_count == 2U);
    feed_ack(SESSION_B, 3U, 13050U);

    /*
     * Session C changes while the P0 slot is being consumed. The existing
     * stop sequence must remain active, not be replaced or restarted.
     */
    length = make_bench_arm(payload, 9U, 0xC001U);
    queue_frame(SESSION_C, 1U, payload, length, 13900U);
    service_at(14000U);
    assert(RobotFirmwareApp_HostTestGetSessionChangePending() == 1U);
    assert(RobotFirmwareApp_HostTestGetStopSlotValid() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(RobotFirmwareApp_HostTestGetStopActive() == 1U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(fake.stop_count == 2U);
    assert(fake.apply_count == 2U);
    feed_ack(SESSION_C, 1U, 14050U);

    /* A delayed command from the retired B session is not motion authority. */
    length = make_motion(payload, 10U, 0xB201U,
                         ROBOT_CONTROL_COMMAND_SET_MOTION);
    queue_frame(SESSION_B, 4U, payload, length, 14900U);
    service_at(15000U);
    /* Session C's pending rollover is consumed before stale B data is parsed. */
    assert(RobotFirmwareApp_HostTestGetSessionChangePending() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 0U);
    assert(fake.apply_count == 2U);
    assert(fake.stop_count == 2U);
    feed_ack(SESSION_B, 4U, 15050U);

    /* Only fake platform feedback may complete the local stop. */
    fake.stopped = 1U;
    length = make_heartbeat(payload, 11U, 2U);
    queue_frame(SESSION_B, 5U, payload, length, 15900U);
    service_at(16000U);
    assert(RobotFirmwareApp_HostTestGetSessionChangePending() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(RobotFirmwareApp_HostTestGetStopActive() == 0U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 0U);
    feed_ack(SESSION_B, 5U, 16050U);

    /*
     * Once the boot exception has been consumed, a later ARM must require
     * fresh stopped feedback. This catches accidental reuse of the exception.
     */
    fake.stopped = 0U;
    length = make_bench_arm(payload, 12U, 0xB002U);
    queue_frame(SESSION_B, 6U, payload, length, 16900U);
    service_at(17000U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 0U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(fake.apply_count == 2U);
    feed_ack(SESSION_B, 6U, 17050U);

    /* A fresh explicit ARM is accepted only after stopped feedback is true. */
    fake.stopped = 1U;
    length = make_bench_arm(payload, 13U, 0xB003U);
    queue_frame(SESSION_B, 7U, payload, length, 17900U);
    service_at(18000U);
    assert(RobotFirmwareApp_HostTestIsArmed() == 1U);
    assert(RobotFirmwareApp_HostTestGetMotionState() ==
           ROBOT_MOTION_CONTROLLER_READY);
    assert(RobotFirmwareApp_HostTestGetMotionControllerReady() == 1U);
    assert(fake.apply_count == 2U);
    assert(tx_count >= 13U);
}

int main(void)
{
    test_firmware_service_session_rollover();
    test_imu_processing_waits_for_scheduler_slack();
    test_scheduler_fault_lockout_and_stop_maintenance();
    puts("ROBOT FIRMWARE SESSION ROLLOVER tests: PASS");
    return 0;
}
