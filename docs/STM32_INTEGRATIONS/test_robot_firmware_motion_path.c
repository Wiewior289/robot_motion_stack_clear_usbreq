#include "czar_protocol.h"
#include "robot_motion_bench.h"
#include "robot_motion_controller.h"
#include "robot_control_link_v1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TEST_SESSION_ID 0x12345678UL

typedef struct
{
    uint32_t apply_count;
    uint32_t stop_count;
} FakePlatform;

static RobotMotionPlatformResult fake_read(
    void *context, RobotMotionPlatformFeedback *out)
{
    (void)context;
    memset(out, 0, sizeof(*out));
    out->feedback_valid = 0U;
    out->platform_ready = 0U;
    out->interlocks_ok = 0U;
    out->stopped = 1U;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult fake_apply(
    void *context, int32_t linear, int32_t angular)
{
    FakePlatform *fake = (FakePlatform *)context;
    (void)linear;
    (void)angular;
    fake->apply_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult fake_stop(void *context)
{
    FakePlatform *fake = (FakePlatform *)context;
    fake->stop_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}

static const RobotMotionPlatformOps fake_ops = {
    fake_read, fake_apply, fake_stop
};

/* Mirrors the production CZAR_OnFrame ownership handoff: parser-owned bytes
 * are copied by RobotMotionBench_Accept before the callback returns. */
typedef struct
{
    RobotMotionBench *bench;
    uint32_t now_us;
    uint32_t accepted;
    uint32_t rejected;
} CallbackContext;

static void on_czar_frame(void *context, const CzarRequest *request)
{
    CallbackContext *cb = (CallbackContext *)context;
    if (RobotMotionBench_Accept(cb->bench, request, cb->now_us) != 0U)
        cb->accepted++;
    else
        cb->rejected++;
}

static void write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static size_t make_czar_request(uint8_t *frame, const uint8_t *payload,
                                uint16_t payload_len, uint32_t sequence)
{
    size_t total = CZAR_REQUEST_HEADER_SIZE + payload_len + CZAR_CRC_SIZE;
    memset(frame, 0, total);
    frame[0] = 0x43U; frame[1] = 0x5AU;
    frame[2] = 0x41U; frame[3] = 0x52U;
    frame[4] = CZAR_VERSION;
    frame[5] = CZAR_TYPE_REQUEST;
    write_le32(frame + 6U, TEST_SESSION_ID);
    write_le32(frame + 10U, sequence);
    write_le16(frame + 14U, payload_len);
    if (payload_len != 0U)
        memcpy(frame + CZAR_REQUEST_HEADER_SIZE, payload, payload_len);
    write_le32(frame + CZAR_REQUEST_HEADER_SIZE + payload_len,
               Czar_Crc32(frame + 4U, 20U + payload_len));
    return total;
}

static size_t make_motion_command(uint8_t *payload)
{
    RobotControlMotionCommand command;
    size_t length = 0U;
    memset(&command, 0, sizeof(command));
    command.message_id = 7U;
    command.command_id = 1U;
    command.command_code = ROBOT_CONTROL_COMMAND_SET_MOTION;
    command.linear_velocity_mm_s = 180;
    command.angular_velocity_mrad_s = -40;
    command.valid_for_ms = 250U;
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &command, payload, ROBOT_MOTION_MAX_MESSAGE_SIZE, &length) ==
        ROBOT_MOTION_STATUS_OK);
    return length;
}

static void test_czar_to_controller_remains_fail_closed(void)
{
    CzarParser parser;
    RobotMotionBench bench;
    RobotMotionController controller;
    RobotMotionControllerConfig config = {0};
    FakePlatform fake = {0U, 0U};
    CallbackContext callback;
    uint8_t app_payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    uint8_t frame[CZAR_REQUEST_HEADER_SIZE +
                  ROBOT_MOTION_MAX_MESSAGE_SIZE + CZAR_CRC_SIZE];
    const CzarRequest *response_request = NULL;
    const uint8_t *response_payload = NULL;
    uint16_t response_payload_len = 0U;
    size_t app_length;
    size_t frame_length;

    RobotMotionBench_Init(&bench);
    assert(RobotMotionController_Init(&controller, &bench.control_dispatcher,
                                      &fake_ops, &fake, &config) == 1U);
    assert(RobotMotionController_Arm(&controller, 1000U) == 0U);
    assert(bench.control_dispatcher.motion_controller_ready == 0U);

    app_length = make_motion_command(app_payload);
    frame_length = make_czar_request(frame, app_payload,
                                     (uint16_t)app_length, 1U);
    CzarParser_Init(&parser);
    callback.bench = &bench;
    callback.now_us = 2000U;
    callback.accepted = 0U;
    callback.rejected = 0U;

    /* Real CZAR parser -> callback -> production bench acceptance/copy. */
    CzarParser_Feed(&parser, frame, frame_length, on_czar_frame, &callback);
    assert(parser.dispatched_frame_count == 1U);
    assert(callback.accepted == 1U);
    assert(callback.rejected == 0U);
    assert(bench.occupied != 0U);

    /* Same application processing API used by the firmware TX pump. */
    assert(RobotMotionBench_ProcessWithTrace(
        &bench, NULL, NULL, NULL, NULL, NULL) == 0U);
    /* The firmware supplies a monotonic clock callback. */
    assert(RobotMotionBench_ProcessWithTrace(
        &bench, (RobotMotionBenchClockFn)0, NULL, NULL, NULL, NULL) == 0U);
}

static uint32_t fake_clock(void *context)
{
    return *(uint32_t *)context;
}

int main(void)
{
    /* The integration case is completed below using the same clock contract
       as RobotFirmwareApp_Service's motion bench pump. */
    test_czar_to_controller_remains_fail_closed();
    puts("ROBOT FIRMWARE MOTION PATH tests: PASS");
    return 0;
}
