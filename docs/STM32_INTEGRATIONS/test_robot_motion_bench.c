#include "robot_motion_bench.h"
#include "robot_service_timing_link_v1.h"
#include "robot_control_link_v1.h"
#include "robot_application_router.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t imu_golden[88] = {
    0x01,0x01,0x00,0x00,0x4C,0x00,0x00,0x00,0x04,0x03,0x02,0x01,
    0x88,0x77,0x66,0x55,0x08,0x07,0x06,0x05,0x04,0x03,0x02,0x01,
    0x08,0x07,0x06,0x05,0x04,0x03,0x02,0x01,0x01,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x2C,0x00,0x01,0x00,
    0x44,0x33,0x22,0x11,0x08,0x07,0x06,0x05,0x04,0x03,0x02,0x01,
    0x03,0x01,0x06,0x01,0x00,0x00,0x80,0x3F,0x00,0x00,0x00,0xC0,
    0x00,0x00,0x00,0x3F,0xCD,0xCC,0xCC,0x3D,0xCD,0xCC,0x4C,0xBE,
    0x9A,0x99,0x99,0x3E
};

typedef struct { uint32_t values[2]; uint8_t index; uint8_t led_action; uint8_t led_accept; } TestContext;

static uint32_t test_clock(void *context)
{
    TestContext *c = (TestContext *)context;
    return c->values[c->index++];
}
static uint8_t test_led(void *context, uint8_t action)
{
    TestContext *c = (TestContext *)context;
    c->led_action = action;
    return c->led_accept;
}
static void put_u32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static void put_u64(uint8_t *p, uint64_t v)
{
    put_u32(p,(uint32_t)v); put_u32(p+4U,(uint32_t)(v>>32));
}
static void make_request(CzarRequest *r, uint8_t *payload, uint16_t len)
{
    memset(r,0,sizeof(*r));
    r->version=CZAR_VERSION; r->type=CZAR_TYPE_REQUEST;
    r->session_id=0x12345678UL; r->sequence=77U;
    r->payload=payload; r->payload_len=len; r->status=CZAR_STATUS_OK;
}
static void test_impact_response_and_payload_copy(void)
{
    RobotMotionBench b;
    CzarRequest request;
    const CzarRequest *response_request;
    const uint8_t *response_payload;
    uint16_t response_len;
    uint8_t payload[sizeof(imu_golden)];
    RobotMotionResult result;
    uint32_t response_message_id;
    uint8_t czar_response[CZAR_RESPONSE_MAX_FRAME_SIZE];
    size_t czar_response_len;
    TestContext context={{1000U,1007U},0U,0U,1U};

    memcpy(payload,imu_golden,sizeof(payload));
    put_u32(payload+64U,0x41F00000UL); /* X = 30 m/s^2. */
    make_request(&request,payload,sizeof(payload));
    RobotMotionBench_Init(&b);
    assert(RobotMotionBench_Accept(&b,&request,900U)==1U);
    memset(payload,0xA5,sizeof(payload)); /* parser memory is no longer needed */
    assert(RobotMotionBench_Accept(&b,&request,901U)==0U);
    assert(RobotMotionBench_Process(&b,test_clock,test_led,&context)==1U);
    assert(context.index==2U && context.led_action==ROBOT_MOTION_LED_SINGLE_PULSE);
    assert(RobotMotionBench_GetResponse(&b,&response_request,&response_payload,&response_len)==1U);
    assert(response_request->status==CZAR_STATUS_OK);
    assert(response_request->session_id==0x12345678UL && response_request->sequence==77U);
    assert(response_payload!=NULL && response_len==52U);
    assert(response_len != sizeof(imu_golden));
    czar_response_len = Czar_BuildResponse(czar_response, sizeof(czar_response),
                                           response_request, 900U, 1200U,
                                           response_payload, response_len);
    assert(czar_response_len == CZAR_RESPONSE_HEADER_SIZE + 52U + CZAR_CRC_SIZE);
    assert(czar_response[5U] == CZAR_TYPE_RESPONSE);
    assert(czar_response[24U] == CZAR_STATUS_OK);
    assert(czar_response[14U] == 52U && czar_response[15U] == 0U);
    assert(memcmp(czar_response + CZAR_RESPONSE_HEADER_SIZE,
                  response_payload, response_len) == 0);
    assert(RobotMotion_DecodeMotionResult(response_payload,response_len,
                                          &response_message_id,&result)==ROBOT_MOTION_STATUS_OK);
    assert(response_message_id==1U);
    assert(result.in_reply_to_message_id==0x01020304UL);
    assert(result.event_type==ROBOT_MOTION_EVENT_IMPACT);
    assert(result.event_id==1U && result.trigger_sample_sequence==0x11223344UL);
    assert(result.analysis_duration_us==7U);
    assert(result.led_action==ROBOT_MOTION_LED_SINGLE_PULSE);
    assert((result.result_flags & ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED)!=0U);
    assert(result.records_received==1U && result.records_used==1U && result.records_rejected==0U);
    RobotMotionBench_Complete(&b);
}
static void test_none_when_led_busy_and_lift_persistence(void)
{
    RobotMotionBench b;
    CzarRequest request;
    uint8_t payload[sizeof(imu_golden)];
    const CzarRequest *rr;
    const uint8_t *rp;
    uint16_t rl;
    RobotMotionResult result;
    uint32_t mid;
    TestContext c={{10U,12U},0U,0U,0U};
    uint32_t n;

    RobotMotionBench_Init(&b);
    for(n=0U;n<4U;n++)
    {
        memcpy(payload,imu_golden,sizeof(payload));
        put_u64(payload+16U,1000000000ULL+(n*20000000ULL));
        put_u64(payload+24U,1000000000ULL+(n*20000000ULL));
        put_u64(payload+52U,1000000000ULL+(n*20000000ULL));
        put_u32(payload+64U,0U);
        put_u32(payload+68U,0U);
        put_u32(payload+72U,0x41800000UL); /* Z = 16 m/s^2. */
        make_request(&request,payload,sizeof(payload));
        assert(RobotMotionBench_Accept(&b,&request,100U+n)==1U);
        c.index=0U; c.values[0]=10U; c.values[1]=12U;
        assert(RobotMotionBench_Process(&b,test_clock,test_led,&c)==1U);
        assert(RobotMotionBench_GetResponse(&b,&rr,&rp,&rl)==1U);
        assert(RobotMotion_DecodeMotionResult(rp,rl,&mid,&result)==ROBOT_MOTION_STATUS_OK);
        if(n<3U) assert(result.event_type==ROBOT_MOTION_EVENT_NONE);
        else
        {
            assert(result.event_type==ROBOT_MOTION_EVENT_LIFT_Z);
            assert(result.trigger_event_timestamp_ns==1060000000ULL);
            assert(result.trigger_sample_sequence==0x11223344UL);
            assert(result.led_action==ROBOT_MOTION_LED_NONE);
            assert((result.result_flags & ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED)==0U);
        }
        RobotMotionBench_Complete(&b);
    }
}
static void test_application_error_mapping(void)
{
    RobotMotionBench b;
    CzarRequest request;
    uint8_t payload[sizeof(imu_golden)];
    const CzarRequest *rr;
    const uint8_t *rp;
    uint16_t rl;
    TestContext c={{1U,2U},0U,0U,1U};

    RobotMotionBench_Init(&b);
    memcpy(payload,imu_golden,sizeof(payload));
    payload[1]=0x7FU; /* Unassigned application type. */
    make_request(&request,payload,sizeof(payload));
    assert(RobotMotionBench_Accept(&b,&request,0U)==1U);
    assert(RobotMotionBench_Process(&b,test_clock,test_led,&c)==1U);
    assert(RobotMotionBench_GetResponse(&b,&rr,&rp,&rl)==1U);
    assert(rr->status==CZAR_STATUS_UNSUPPORTED_TYPE && rp==NULL && rl==0U);
    RobotMotionBench_Complete(&b);

    memcpy(payload,imu_golden,sizeof(payload));
    payload[0]=2U; /* Unsupported schema version is a payload error in CZAR V1 adapter. */
    make_request(&request,payload,sizeof(payload));
    assert(RobotMotionBench_Accept(&b,&request,0U)==1U);
    assert(RobotMotionBench_Process(&b,test_clock,test_led,&c)==1U);
    assert(RobotMotionBench_GetResponse(&b,&rr,&rp,&rl)==1U);
    assert(rr->status==CZAR_STATUS_PAYLOAD_ERROR && rp==NULL && rl==0U);
}

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_f32(uint8_t *p, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    put_u32(p, bits);
}

static void make_config_set(uint8_t payload[ROBOT_MOTION_CONFIG_WIRE_SIZE])
{
    size_t o = 18U;
    memset(payload, 0, ROBOT_MOTION_CONFIG_WIRE_SIZE);
    payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    payload[1] = ROBOT_MOTION_TYPE_CONFIG_COMMAND;
    put_u16(payload + 4U, ROBOT_MOTION_CONFIG_BODY_SIZE);
    put_u32(payload + 8U, 0x9001U);
    payload[12U] = ROBOT_MOTION_CONFIG_CMD_SET;
    put_u32(payload + 14U, 999U); /* Sender ID is ignored by STM32. */

    put_f32(payload + o, 2.0f); o += 4U;
    put_f32(payload + o, 2.0f); o += 4U;
    put_f32(payload + o, 2.0f); o += 4U;
    put_f32(payload + o, 0.5f); o += 4U;
    put_f32(payload + o, 0.5f); o += 4U;
    put_f32(payload + o, 0.5f); o += 4U;
    put_f32(payload + o, 100.0f); o += 4U;
    put_f32(payload + o, 50.0f); o += 4U;
    put_f32(payload + o, 25.0f); o += 4U;
    put_u16(payload + o, 10U); o += 2U;
    put_u16(payload + o, 2U); o += 2U;
    put_u16(payload + o, 2U); o += 2U;
    put_u16(payload + o, 0U);
}

static void make_single_accel_batch(uint8_t payload[sizeof(imu_golden)],
                                    uint32_t message_id,
                                    uint32_t sample_sequence,
                                    uint64_t timestamp_ns,
                                    float x,
                                    float y,
                                    float z)
{
    memcpy(payload, imu_golden, sizeof(imu_golden));
    put_u32(payload + 8U, message_id);
    put_u64(payload + 16U, timestamp_ns);
    put_u64(payload + 24U, timestamp_ns);
    put_u32(payload + 48U, sample_sequence);
    put_u64(payload + 52U, timestamp_ns);
    put_f32(payload + 64U, x);
    put_f32(payload + 68U, y);
    put_f32(payload + 72U, z);
    put_f32(payload + 76U, 0.0f);
    put_f32(payload + 80U, 0.0f);
    put_f32(payload + 84U, 0.0f);
}

static void test_control_plane_dispatch_without_motion_executor(void)
{
    RobotMotionBench bench;
    CzarRequest request;
    const CzarRequest *response_request;
    const uint8_t *response_payload;
    uint16_t response_len;
    RobotControlHeartbeat heartbeat;
    RobotControlMotionCommand command;
    RobotControlMotionStatus status;
    TestContext context = {{1U, 2U}, 0U, 0U, 0U};
    uint8_t payload[ROBOT_MOTION_HEADER_SIZE + ROBOT_CONTROL_MOTION_COMMAND_BODY_SIZE];
    size_t payload_len = 0U;

    RobotMotionBench_Init(&bench);

    /* HEARTBEAT is answered with a valid status snapshot in SAFE_STANDBY. */
    memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = 0x11223344U;
    heartbeat.heartbeat_counter = 7U;
    heartbeat.android_state = 1U;
    assert(RobotControlLinkV1_EncodeHeartbeat(
        &heartbeat, payload, sizeof(payload), &payload_len) == ROBOT_MOTION_STATUS_OK);
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 10U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(RobotControlLinkV1_DecodeMotionStatus(
        response_payload, response_len, &status) == ROBOT_MOTION_STATUS_OK);
    assert(status.in_reply_to_message_id == heartbeat.message_id);
    assert(status.command_id == 0U);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_NONE);
    assert(status.motion_state == ROBOT_CONTROL_STATE_SAFE_STANDBY);
    RobotMotionBench_Complete(&bench);

    /* SET_MOTION is parsed, but cannot be accepted without a motion executor. */
    memset(&command, 0, sizeof(command));
    command.message_id = 0x22334455U;
    command.command_id = 41U;
    command.command_code = ROBOT_CONTROL_COMMAND_SET_MOTION;
    command.valid_for_ms = 250U;
    command.linear_velocity_mm_s = 100;
    command.angular_velocity_mrad_s = 0;
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &command, payload, sizeof(payload), &payload_len) == ROBOT_MOTION_STATUS_OK);
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 20U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(RobotControlLinkV1_DecodeMotionStatus(
        response_payload, response_len, &status) == ROBOT_MOTION_STATUS_OK);
    assert(status.in_reply_to_message_id == command.message_id);
    assert(status.command_id == command.command_id);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_REJECTED_BAD_STATE);
    assert(status.motion_state == ROBOT_CONTROL_STATE_SAFE_STANDBY);
    RobotMotionBench_Complete(&bench);

    /* P0 STOP is accepted by the dispatcher even while motion readiness is false.
     * Physical stopping remains unconfirmed because this bench has no active executor. */
    command.message_id++;
    command.command_id++;
    command.command_code = ROBOT_CONTROL_COMMAND_STOP;
    command.valid_for_ms = 0U;
    command.linear_velocity_mm_s = 0;
    command.angular_velocity_mrad_s = 0;
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &command, payload, sizeof(payload), &payload_len) == ROBOT_MOTION_STATUS_OK);
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 30U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(RobotControlLinkV1_DecodeMotionStatus(
        response_payload, response_len, &status) == ROBOT_MOTION_STATUS_OK);
    assert(status.command_id == command.command_id);
    assert(status.command_result == ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(status.motion_state == ROBOT_CONTROL_STATE_SAFE_STANDBY);
    RobotMotionBench_Complete(&bench);
}

static void test_config_set_v2_axis_detection_and_session_reset(void)
{
    RobotMotionBench bench;
    CzarRequest request;
    const CzarRequest *response_request;
    const uint8_t *response_payload;
    uint16_t response_len;
    uint8_t config_payload[ROBOT_MOTION_CONFIG_WIRE_SIZE];
    uint8_t imu_payload[sizeof(imu_golden)];
    TestContext context = {{100U, 108U}, 0U, 0U, 1U};
    uint32_t i;
    uint64_t timestamp_ns;

    RobotMotionBench_Init(&bench);
    make_config_set(config_payload);
    make_request(&request, config_payload, sizeof(config_payload));
    request.session_id = 0x11112222U;
    assert(RobotMotionBench_Accept(&bench, &request, 10U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(bench.config_active == 1U);
    assert(bench.config.config_id == 2U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(response_len == ROBOT_MOTION_CONFIG_WIRE_SIZE);
    assert(response_payload[1U] == ROBOT_MOTION_TYPE_CONFIG_RESPONSE);
    assert(response_payload[14U] == 2U);
    RobotMotionBench_Complete(&bench);

    /* Warm up the 10-sample baseline at [0, 0, 9.8] m/s^2. */
    for (i = 0U; i < 10U; i++)
    {
        timestamp_ns = 1000000000ULL + ((uint64_t)i * 10000000ULL);
        make_single_accel_batch(imu_payload, 1U + i, i, timestamp_ns,
                                0.0f, 0.0f, 9.8f);
        make_request(&request, imu_payload, sizeof(imu_payload));
        request.session_id = 0x11112222U;
        assert(RobotMotionBench_Accept(&bench, &request, 20U + i) == 1U);
        context.index = 0U;
        assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
        assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                            &response_payload, &response_len) == 1U);
        /* Stationary batches carry only the compact V2 result, never a periodic snapshot. */
        assert(response_len == ROBOT_MOTION_RESULT_V2_WIRE_SIZE);
        assert(response_payload[1U] == ROBOT_MOTION_TYPE_MOTION_RESULT_V2);
        assert(response_payload[22U] == ROBOT_MOTION_V2_EVENT_NONE);
        assert(response_payload[52U] == 2U);
        RobotMotionBench_Complete(&bench);
    }

    /* A second stationary window primes the compensated-signal baseline. */
    for (i = 0U; i < 10U; i++)
    {
        timestamp_ns = 1100000000ULL + ((uint64_t)i * 10000000ULL);
        make_single_accel_batch(imu_payload, 30U + i, 10U + i, timestamp_ns,
                                0.0f, 0.0f, 9.8f);
        make_request(&request, imu_payload, sizeof(imu_payload));
        request.session_id = 0x11112222U;
        assert(RobotMotionBench_Accept(&bench, &request, 40U + i) == 1U);
        context.index = 0U;
        assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
        assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                            &response_payload, &response_len) == 1U);
        assert(response_payload[22U] == ROBOT_MOTION_V2_EVENT_NONE);
        RobotMotionBench_Complete(&bench);
    }

    /* Two consecutive X residuals over the configured 2.0 m/s^2 threshold. */
    for (i = 0U; i < ROBOT_MOTION_DETECTOR_EVENT_WINDOW; i++)
    {
        timestamp_ns = 1200000000ULL + ((uint64_t)i * 10000000ULL);
        make_single_accel_batch(imu_payload, 100U + i, 20U + i,
                                timestamp_ns, 2.5f, 0.0f, 9.8f);
        make_request(&request, imu_payload, sizeof(imu_payload));
        request.session_id = 0x11112222U;
        assert(RobotMotionBench_Accept(&bench, &request, 40U + i) == 1U);
        context.index = 0U;
        context.led_action = 0U;
        assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
        assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                            &response_payload, &response_len) == 1U);
        /* Diagnostic cadence is global; the extra startup calibration window
         * shifts which event sample carries the extended payload. */
        if (response_len == ROBOT_MOTION_V2_DIAGNOSTIC_WIRE_SIZE)
            assert(response_payload[1U] == ROBOT_MOTION_TYPE_MOTION_RESULT_V2_DIAGNOSTIC);
        else
        {
            assert(response_len == ROBOT_MOTION_RESULT_V2_WIRE_SIZE);
            assert(response_payload[1U] == ROBOT_MOTION_TYPE_MOTION_RESULT_V2);
        }
        if (i < (ROBOT_MOTION_DETECTOR_EVENT_WINDOW - 1U))
        {
            assert(response_payload[22U] == ROBOT_MOTION_V2_EVENT_NONE);
        }
        else
        {
            assert(response_payload[22U] == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
            assert(response_payload[51U] == ROBOT_MOTION_V2_AXIS_X);
            assert(response_payload[52U] == 2U);
            assert(response_payload[50U] == ROBOT_MOTION_V2_LED_SINGLE);
            assert(context.led_action == ROBOT_MOTION_V2_LED_SINGLE);
        }
        RobotMotionBench_Complete(&bench);
    }

    /* A fresh CZAR session restores DEFAULT and disables adaptive V2. */
    memset(config_payload, 0, sizeof(config_payload));
    config_payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    config_payload[1] = ROBOT_MOTION_TYPE_CONFIG_COMMAND;
    put_u16(config_payload + 4U, ROBOT_MOTION_CONFIG_BODY_SIZE);
    put_u32(config_payload + 8U, 0x9002U);
    config_payload[12U] = ROBOT_MOTION_CONFIG_CMD_GET;
    make_request(&request, config_payload, sizeof(config_payload));
    request.session_id = 0x33334444U;
    assert(RobotMotionBench_Accept(&bench, &request, 100U) == 1U);
    assert(bench.config_active == 0U);
    assert(bench.config.config_id == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_payload[1U] == ROBOT_MOTION_TYPE_CONFIG_RESPONSE);
    assert(response_payload[14U] == 1U);
    RobotMotionBench_Complete(&bench);
}


static void make_empty_app_message(uint8_t payload[ROBOT_MOTION_HEADER_SIZE],
                                   uint8_t message_type,
                                   uint8_t schema_version)
{
    memset(payload, 0, ROBOT_MOTION_HEADER_SIZE);
    payload[0] = schema_version;
    payload[1] = message_type;
    payload[8] = 1U;
}

static void test_application_router_direction_and_header_guards(void)
{
    RobotMotionBench bench;
    CzarRequest request;
    RobotControlHeartbeat heartbeat;
    RobotControlMotionStatus motion_status;
    const CzarRequest *response_request;
    const uint8_t *response_payload;
    uint16_t response_len;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t payload_len = 0U;
    TestContext context = {{1U, 2U}, 0U, 0U, 0U};
    static const uint8_t non_request_types[] = {
        ROBOT_CONTROL_TYPE_MOTION_STATUS,
        ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY_REQUEST,
        ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY,
        ROBOT_APPLICATION_TYPE_SERVICE_TIMING_RESPONSE,
        ROBOT_APPLICATION_TYPE_BENCH_CONTROL_RESPONSE,
        ROBOT_APPLICATION_TYPE_VISION_EVENT
    };
    size_t i;

    RobotMotionBench_Init(&bench);
    memset(&heartbeat, 0, sizeof(heartbeat));
    heartbeat.message_id = 100U;
    heartbeat.heartbeat_counter = 1U;
    assert(RobotControlLinkV1_EncodeHeartbeat(
        &heartbeat, payload, sizeof(payload), &payload_len) == ROBOT_MOTION_STATUS_OK);
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 100U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(bench.control_dispatcher.heartbeat_seen == 1U);
    assert(bench.control_dispatcher.last_heartbeat_us == 100U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(RobotControlLinkV1_DecodeMotionStatus(
        response_payload, response_len, &motion_status) == ROBOT_MOTION_STATUS_OK);
    RobotMotionBench_Complete(&bench);

    /* A wrong schema version must not reach or mutate the control dispatcher. */
    payload[0] = 2U;
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 200U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_PAYLOAD_ERROR);
    assert(response_payload == NULL && response_len == 0U);
    assert(bench.control_dispatcher.last_heartbeat_us == 100U);
    RobotMotionBench_Complete(&bench);

    /* Response-only, reserved and unimplemented telemetry types are rejected. */
    for (i = 0U; i < sizeof(non_request_types); i++)
    {
        make_empty_app_message(payload, non_request_types[i],
                               ROBOT_MOTION_SCHEMA_VERSION);
        make_request(&request, payload, ROBOT_MOTION_HEADER_SIZE);
        assert(RobotMotionBench_Accept(&bench, &request, 300U + (uint32_t)i) == 1U);
        assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
        assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                            &response_payload, &response_len) == 1U);
        assert(response_request->status == CZAR_STATUS_UNSUPPORTED_TYPE);
        assert(response_payload == NULL && response_len == 0U);
        assert(bench.control_dispatcher.last_heartbeat_us == 100U);
        RobotMotionBench_Complete(&bench);
    }
}

static void test_service_timing_snapshot_and_deferred_reset(void)
{
    RobotMotionBench bench;
    RobotServiceTimingProbe probe;
    RobotServiceTimingRequest timing_request;
    RobotServiceTimingResponse timing_response;
    CzarRequest request;
    const CzarRequest *response_request;
    const uint8_t *response_payload;
    uint16_t response_len;
    uint8_t payload[ROBOT_SERVICE_TIMING_REQUEST_WIRE_SIZE];
    size_t payload_len = 0U;
    TestContext context = {{1U, 2U}, 0U, 0U, 0U};

    RobotMotionBench_Init(&bench);
    RobotServiceTimingProbe_Init(&probe);
    RobotMotionBench_SetServiceTimingProbe(&bench, &probe);
    assert(RobotServiceTimingProbe_Begin(&probe, 100U) == 1U);
    assert(RobotServiceTimingProbe_End(&probe, 112U) == 1U);
    assert(RobotServiceTimingProbe_Begin(&probe, 150U) == 1U);
    assert(RobotServiceTimingProbe_End(&probe, 169U) == 1U);

    timing_request.message_id = 0x1234U;
    timing_request.operation = ROBOT_SERVICE_TIMING_OPERATION_SNAPSHOT;
    assert(RobotServiceTimingLinkV1_EncodeRequest(
        &timing_request, payload, sizeof(payload), &payload_len) == ROBOT_MOTION_STATUS_OK);
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 200U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(RobotServiceTimingLinkV1_DecodeResponse(
        response_payload, response_len, &timing_response) == ROBOT_MOTION_STATUS_OK);
    assert(timing_response.in_reply_to_message_id == timing_request.message_id);
    assert(timing_response.snapshot.sample_count == 2U);
    assert(timing_response.snapshot.last_execution_us == 19U);
    assert(timing_response.snapshot.max_execution_us == 19U);
    assert(timing_response.snapshot.last_entry_interval_us == 50U);
    assert(timing_response.snapshot.max_entry_interval_us == 50U);
    RobotMotionBench_Complete(&bench);

    timing_request.message_id++;
    timing_request.operation = ROBOT_SERVICE_TIMING_OPERATION_RESET;
    assert(RobotServiceTimingLinkV1_EncodeRequest(
        &timing_request, payload, sizeof(payload), &payload_len) == ROBOT_MOTION_STATUS_OK);
    make_request(&request, payload, (uint16_t)payload_len);
    assert(RobotMotionBench_Accept(&bench, &request, 250U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response_payload, &response_len) == 1U);
    assert(RobotServiceTimingLinkV1_DecodeResponse(
        response_payload, response_len, &timing_response) == ROBOT_MOTION_STATUS_OK);
    assert(timing_response.result == ROBOT_SERVICE_TIMING_RESULT_RESET_SCHEDULED);
    assert(timing_response.snapshot.sample_count == 2U);
    assert(bench.service_timing_reset_pending == 1U);
    RobotMotionBench_Complete(&bench);

    assert(RobotMotionBench_ApplyPendingServiceTimingReset(&bench) == 1U);
    assert(bench.service_timing_reset_pending == 0U);
    assert(RobotServiceTimingProbe_GetSnapshot(&probe, &timing_response.snapshot) == 1U);
    assert(timing_response.snapshot.sample_count == 0U);
    assert(timing_response.snapshot.max_execution_us == 0U);
}


static uint8_t fake_bench_control(void *context, uint8_t operation,
                                  uint32_t now_us, uint8_t *state,
                                  uint8_t *reason, uint8_t *armed,
                                  uint32_t *fault_flags)
{
    uint8_t *calls = (uint8_t *)context;
    (void)now_us;
    (*calls)++;
    *state = (operation == 1U) ? 1U : 0U;
    *reason = 0U;
    *armed = (operation == 1U) ? 1U : 0U;
    *fault_flags = 0U;
    return 1U;
}

static void test_bench_control_arm_disarm_response(void)
{
    RobotMotionBench bench;
    CzarRequest request;
    const CzarRequest *response_request;
    const uint8_t *response;
    uint16_t response_len;
    uint8_t payload[20] = {0};
    uint8_t calls = 0U;
    TestContext context = {{1U, 2U}, 0U, 0U, 0U};

    RobotMotionBench_Init(&bench);
    RobotMotionBench_SetControlHandler(&bench, fake_bench_control, &calls);
    payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    payload[1] = ROBOT_APPLICATION_TYPE_BENCH_CONTROL_COMMAND;
    payload[4] = 8U;
    put_u32(payload + 8U, 0x11223344U);
    put_u32(payload + 12U, 0x55667788U);
    payload[16U] = 1U; /* ARM */
    make_request(&request, payload, sizeof(payload));
    assert(RobotMotionBench_Accept(&bench, &request, 1234U) == 1U);
    assert(bench.request_payload_len == 20U);
    assert(bench.request_payload[4U] == 8U);
    {
        RobotApplicationRoute route = ROBOT_APPLICATION_ROUTE_UNSUPPORTED;
        assert(RobotApplicationRouter_Classify(
            bench.request_payload, bench.request_payload_len, &route) ==
            ROBOT_MOTION_STATUS_OK);
        assert(route == ROBOT_APPLICATION_ROUTE_BENCH_CONTROL_COMMAND);
    }
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(response_len == 32U);
    assert(response[1U] == ROBOT_APPLICATION_TYPE_BENCH_CONTROL_RESPONSE);
    assert(response[20U] == 1U && response[21U] == 1U);
    assert(response[12U] == 0x44U && response[15U] == 0x11U);
    assert(response[16U] == 0x88U && response[19U] == 0x55U);
    assert(response[22U] == 1U && response[23U] == 0U && response[24U] == 1U);
    assert(response[25U] == 0U && response[26U] == 0U && response[27U] == 0U);
    assert(response[28U] == 0U && response[31U] == 0U);
    assert(calls == 1U);
    RobotMotionBench_Complete(&bench);

    payload[8U] = 0x45U;
    payload[16U] = 2U; /* DISARM */
    make_request(&request, payload, sizeof(payload));
    assert(RobotMotionBench_Accept(&bench, &request, 2234U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response, &response_len) == 1U);
    assert(response[20U] == 2U && response[21U] == 1U);
    assert(response[22U] == 0U && response[24U] == 0U);
    assert(calls == 2U);
    RobotMotionBench_Complete(&bench);

    /* REARM is not an alias for ARM and must not reach the controller callback. */
    payload[16U] = 3U;
    make_request(&request, payload, sizeof(payload));
    assert(RobotMotionBench_Accept(&bench, &request, 3234U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response, &response_len) == 1U);
    assert(response[20U] == 3U && response[21U] == 0U && response[23U] == 0xFEU);
    assert(calls == 2U);
    RobotMotionBench_Complete(&bench);

    payload[17U] = 1U; /* Reserved byte must be zero. */
    make_request(&request, payload, sizeof(payload));
    assert(RobotMotionBench_Accept(&bench, &request, 4234U) == 1U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_PAYLOAD_ERROR);
    assert(response == NULL && response_len == 0U);
    RobotMotionBench_Complete(&bench);
}


static void test_motion_diagnostic_request_and_session_preservation(void)
{
    RobotMotionBench bench;
    CzarRequest request;
    const CzarRequest *response_request;
    const uint8_t *response;
    uint16_t response_len;
    uint8_t payload[ROBOT_MOTION_HEADER_SIZE + 4U] = {0};
    TestContext context = {{1U, 2U}, 0U, 0U, 0U};

    RobotMotionBench_Init(&bench);
    assert(RobotMotionBench_DiagnosticPush(&bench, 1234U,
        ROBOT_MOTION_DIAG_EVENT_ARM_RESULT, ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
        0U, 0xAABBCCDDU, 1, 0, 2U, 0U) == 1U);
    bench.config_session_id = 0x11112222U;
    payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    payload[1] = ROBOT_APPLICATION_TYPE_MOTION_DIAGNOSTIC_REQUEST;
    put_u16(payload + 4U, 4U);
    put_u32(payload + 8U, 0x11223344U);
    payload[12U] = 8U;
    make_request(&request, payload, sizeof(payload));
    request.session_id = 0x33334444U; /* session change must not clear diagnostic history */
    assert(RobotMotionBench_Accept(&bench, &request, 2000U) == 1U);
    assert(bench.diagnostic_ring.count == 2U);
    assert(RobotMotionBench_Process(&bench, test_clock, test_led, &context) == 1U);
    assert(RobotMotionBench_GetResponse(&bench, &response_request,
                                        &response, &response_len) == 1U);
    assert(response_request->status == CZAR_STATUS_OK);
    assert(response_len == ROBOT_MOTION_HEADER_SIZE + 20U + 2U * 32U);
    assert(response[1U] == ROBOT_APPLICATION_TYPE_MOTION_DIAGNOSTIC_RESPONSE);
    assert(response[12U] == 0x44U && response[15U] == 0x11U);
    assert(response[16U] == 1U && response[20U] == 2U && response[28U] == 2U);
    assert(response[40U] == ROBOT_MOTION_DIAG_EVENT_ARM_RESULT);
    assert(response[72U] == ROBOT_MOTION_DIAG_EVENT_SESSION_CHANGE);
    assert(response[44U] == 0xDDU && response[47U] == 0xAAU);
    assert(bench.diagnostic_ring.count == 0U);
    RobotMotionBench_Complete(&bench);
}

typedef struct {
 uint8_t accept, calls;
 uint16_t applied_left, applied_right, requested_left, requested_right;
} StartupDutyTest;
static uint8_t test_startup_duty(void *ctx,uint16_t left,uint16_t right,uint32_t now,
 RobotTractionStartupDutyV1Response *r)
{
 StartupDutyTest*t=(StartupDutyTest*)ctx;(void)now;t->calls++;
 t->requested_left=left;t->requested_right=right;
 r->controller_state=0U;r->armed=0U;r->fault_flags=0U;
 r->applied_left_permille=t->applied_left;r->applied_right_permille=t->applied_right;
 r->reason=t->accept?0U:ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_SAFE_STATE;
 return t->accept;
}
static void test_traction_startup_duty_route(void)
{
 static const uint8_t req[20]={0x01,0x1D,0,0,8,0,0,0,0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,0xFA,0,0x6B,3};
 static const uint8_t rsp[36]={0x01,0x1E,0,0,0x18,0,0,0,9,0,0,0,0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,1,0,0,0,0xFA,0,0x6B,3,0xFA,0,0x6B,3,0,0,0,0};
 RobotMotionBench b;CzarRequest q;const CzarRequest*rr;const uint8_t*rp;uint16_t rl;
 RobotTractionStartupDutyV1Response decoded;StartupDutyTest t={1U,0U,250U,875U,0U,0U};
 TestContext led_ctx={{1U,2U},0U,0U,1U};uint8_t p[20];
 memcpy(p,req,sizeof(p));make_request(&q,p,sizeof(p));q.session_id=0x12345678UL;
 RobotMotionBench_Init(&b);b.next_message_id=9U;
 RobotMotionBench_SetStartupDutyHandler(&b,test_startup_duty,&t);
 assert(RobotMotionBench_Accept(&b,&q,1234U)==1U);
 assert(RobotMotionBench_Process(&b,test_clock,test_led,&led_ctx)==1U);
 assert(RobotMotionBench_GetResponse(&b,&rr,&rp,&rl)==1U);
 assert(rr->status==CZAR_STATUS_OK&&rl==sizeof(rsp)&&memcmp(rp,rsp,sizeof(rsp))==0);
 assert(RobotTractionStartupDutyV1_DecodeResponse(rp,rl,&decoded)==1U);
 assert(decoded.in_reply_to_message_id==0x11223344UL&&decoded.request_id==0x55667788UL);
 assert(decoded.applied_left_permille==250U&&decoded.applied_right_permille==875U);
 assert(t.calls==1U&&t.requested_left==250U&&t.requested_right==875U);RobotMotionBench_Complete(&b);
 t.accept=0U;t.applied_left=200U;t.applied_right=200U;
 memcpy(p,req,sizeof(p));make_request(&q,p,sizeof(p));q.session_id=0x12345678UL;
 assert(RobotMotionBench_Accept(&b,&q,1235U)==1U);
 assert(RobotMotionBench_Process(&b,test_clock,test_led,&led_ctx)==1U);
 assert(RobotMotionBench_GetResponse(&b,&rr,&rp,&rl)==1U);
 assert(RobotTractionStartupDutyV1_DecodeResponse(rp,rl,&decoded)==1U);
 assert(decoded.result==0U&&decoded.reason==ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_SAFE_STATE);
 assert(decoded.applied_left_permille==200U&&decoded.applied_right_permille==200U);
 RobotMotionBench_Complete(&b);
 p[16]=0xE9U;p[17]=3U;make_request(&q,p,sizeof(p));q.session_id=0x12345678UL;
 assert(RobotMotionBench_Accept(&b,&q,1236U)==1U);
 assert(RobotMotionBench_Process(&b,test_clock,test_led,&led_ctx)==1U);
 assert(RobotMotionBench_GetResponse(&b,&rr,&rp,&rl)==1U);
 assert(rr->status==CZAR_STATUS_PAYLOAD_ERROR&&rp==NULL&&rl==0U);
 RobotMotionBench_Complete(&b);
}

static void test_fault_snapshot_uses_reserved_diagnostic_slot(void)
{
    RobotMotionBench bench;
    uint32_t i;
    uint16_t last_index;

    RobotMotionBench_Init(&bench);
    for (i = 0U; i < ROBOT_MOTION_DIAG_RING_NORMAL_CAPACITY; ++i)
    {
        assert(RobotMotionBench_DiagnosticPush(
            &bench, i, 0x0010U, ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
            0U, 0xFFFFFFFFUL, 0, 0, 0U, 0U) == 1U);
    }
    assert(RobotMotionBench_DiagnosticPush(
        &bench, 1000U, 0x0010U, ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
        0U, 0xFFFFFFFFUL, 0, 0, 0U, 0U) == 0U);
    assert(RobotMotionBench_DiagnosticPush(
        &bench, 1001U, ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT,
        ROBOT_MOTION_DIAG_SOURCE_VACUUM_PLATFORM_ADAPTER,
        0U, 0xFFFFFFFFUL, 5, 0, 0U, 0U) == 1U);
    assert(bench.diagnostic_ring.count == ROBOT_MOTION_DIAG_RING_CAPACITY);
    last_index = (uint16_t)((bench.diagnostic_ring.head +
        ROBOT_MOTION_DIAG_RING_CAPACITY - 1U) %
        ROBOT_MOTION_DIAG_RING_CAPACITY);
    assert(bench.diagnostic_ring.records[last_index].event_code ==
           ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT);
}

int main(void)
{
    test_impact_response_and_payload_copy();
    test_none_when_led_busy_and_lift_persistence();
    test_application_error_mapping();
    test_config_set_v2_axis_detection_and_session_reset();
    test_control_plane_dispatch_without_motion_executor();
    test_traction_startup_duty_route();
    test_application_router_direction_and_header_guards();
    test_service_timing_snapshot_and_deferred_reset();
    test_bench_control_arm_disarm_response();
    test_motion_diagnostic_request_and_session_preservation();
    test_fault_snapshot_uses_reserved_diagnostic_slot();
    puts("ROBOT MOTION bench dispatcher tests: PASS");
    return 0;
}
