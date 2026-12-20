#include "czar_protocol.h"
#include "robot_motion_bench.h"
#include "robot_application_router.h"
#include "robot_motion_controller.h"
#include "robot_control_link_v1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TEST_SESSION_ID 0x12345678UL

typedef struct {
    uint32_t apply_count, stop_count;
    int32_t last_linear, last_angular;
    uint8_t stopped;
} FakePlatform;
typedef struct {
    RobotMotionBench *bench;
    uint32_t now_us, accepted, rejected;
    uint8_t last_status;
    RobotMotionController *controller;
} CallbackContext;

static RobotMotionPlatformResult fake_read(void *context, RobotMotionPlatformFeedback *out)
{
    FakePlatform *fake = (FakePlatform *)context;
    memset(out, 0, sizeof(*out));
    out->feedback_valid = 1U; out->platform_ready = 1U;
    out->interlocks_ok = 1U; out->stopped = fake->stopped;
    return ROBOT_MOTION_PLATFORM_OK;
}
static RobotMotionPlatformResult fake_apply(void *context, int32_t linear, int32_t angular)
{
    FakePlatform *fake = (FakePlatform *)context;
    fake->apply_count++; fake->last_linear = linear; fake->last_angular = angular;
    return ROBOT_MOTION_PLATFORM_OK;
}
static RobotMotionPlatformResult fake_stop(void *context)
{
    FakePlatform *fake = (FakePlatform *)context;
    fake->stop_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}
static const RobotMotionPlatformOps fake_ops = { fake_read, fake_apply, fake_stop };

/* Same ownership handoff used by CZAR_OnFrame: Bench_Accept copies parser bytes. */
static void on_czar_frame(void *context, const CzarRequest *request)
{
    CallbackContext *cb = (CallbackContext *)context;
    cb->last_status = request->status;
    if (RobotMotionBench_Accept(cb->bench, request, cb->now_us) != 0U) cb->accepted++;
    else cb->rejected++;
}
static uint32_t fake_clock(void *context) { return *(uint32_t *)context; }
static uint8_t control_handler(void *context, uint8_t operation, uint32_t now_us,
                               uint8_t *state, uint8_t *reason,
                               uint8_t *armed, uint32_t *fault_flags)
{
    CallbackContext *cb = (CallbackContext *)context;
    RobotMotionArmReason arm_reason = ROBOT_MOTION_ARM_REASON_NONE;
    uint8_t accepted = 0U;
    if (operation == 1U)
        accepted = RobotMotionController_ArmWithReason(cb->controller, now_us, &arm_reason);
    else if (operation == 2U) {
        RobotMotionController_Disarm(cb->controller, now_us);
        accepted = 1U;
    }
    *state = (uint8_t)RobotMotionController_GetState(cb->controller);
    *reason = (uint8_t)arm_reason;
    *armed = cb->controller->armed;
    *fault_flags = RobotMotionController_GetFaultFlags(cb->controller);
    return accepted;
}
static void le16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void le32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static size_t make_frame(uint8_t *frame, const uint8_t *payload, uint16_t n)
{
    size_t total = CZAR_REQUEST_HEADER_SIZE + n + CZAR_CRC_SIZE;
    memset(frame, 0, total);
    frame[0]=0x43U; frame[1]=0x5AU; frame[2]=0x41U; frame[3]=0x52U;
    frame[4]=CZAR_VERSION; frame[5]=CZAR_TYPE_REQUEST;
    le32(frame+6U, TEST_SESSION_ID); le32(frame+10U, 1U); le16(frame+14U,n);
    memcpy(frame+CZAR_REQUEST_HEADER_SIZE,payload,n);
    le32(frame+CZAR_REQUEST_HEADER_SIZE+n,Czar_Crc32(frame+4U,20U+n));
    return total;
}
static size_t make_command_id(uint8_t *payload, uint32_t command_id, uint8_t code)
{
    RobotControlMotionCommand c; size_t n=0U; memset(&c,0,sizeof(c));
    c.message_id=7U; c.command_id=command_id; c.command_code=code;
    c.linear_velocity_mm_s=(code == ROBOT_CONTROL_COMMAND_STOP) ? 0 : 80;
    c.angular_velocity_mrad_s=(code == ROBOT_CONTROL_COMMAND_STOP) ? 0 : -40;
    c.valid_for_ms=(code == ROBOT_CONTROL_COMMAND_STOP) ? 0U : 250U;
    assert(RobotControlLinkV1_EncodeMotionCommand(&c,payload,ROBOT_MOTION_MAX_MESSAGE_SIZE,&n)==ROBOT_MOTION_STATUS_OK);
    return n;
}
static void submit_and_process(CzarParser *parser, RobotMotionBench *bench,
                               CallbackContext *cb, uint8_t *payload, size_t n,
                               uint32_t now_us)
{
    uint8_t frame[CZAR_REQUEST_HEADER_SIZE+ROBOT_MOTION_MAX_MESSAGE_SIZE+CZAR_CRC_SIZE];
    size_t total = make_frame(frame, payload, (uint16_t)n);
    cb->now_us = now_us;
    CzarParser_Init(parser);
    CzarParser_Feed(parser, frame, total, on_czar_frame, cb);
    assert(RobotMotionBench_ProcessWithTrace(bench, fake_clock, NULL,
                                             &cb->now_us, NULL, NULL) == 1U);
    assert(RobotMotionBench_IsProcessed(bench) != 0U);
}
static size_t make_arm_payload(uint8_t *payload, uint32_t message_id,
                               uint32_t request_id, uint8_t operation)
{
    memset(payload, 0, 20U);
    payload[0] = ROBOT_MOTION_SCHEMA_VERSION;
    payload[1] = ROBOT_APPLICATION_TYPE_BENCH_CONTROL_COMMAND;
    le16(payload + 4U, 8U);
    le32(payload + 8U, message_id);
    le32(payload + 12U, request_id);
    payload[16U] = operation;
    return 20U;
}

static void test_czar_to_controller_fail_closed(void)
{
    CzarParser parser; RobotMotionBench bench; RobotMotionController controller;
    RobotMotionControllerConfig config={0}; FakePlatform fake={0U}; CallbackContext cb;
    uint8_t app[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    uint8_t frame[CZAR_REQUEST_HEADER_SIZE+ROBOT_MOTION_MAX_MESSAGE_SIZE+CZAR_CRC_SIZE];
    const CzarRequest *response_request=NULL; const uint8_t *response_payload=NULL;
    uint16_t response_len=0U; size_t app_len, frame_len; uint32_t now=2000U;

    RobotMotionBench_Init(&bench);
    assert(RobotMotionController_Init(&controller,&bench.control_dispatcher,&fake_ops,&fake,&config)==1U);
    assert(RobotMotionController_Arm(&controller,1000U)==0U);
    assert(bench.control_dispatcher.motion_controller_ready==0U);

    app_len=make_command_id(app, 1U, ROBOT_CONTROL_COMMAND_SET_MOTION); frame_len=make_frame(frame,app,(uint16_t)app_len);
    CzarParser_Init(&parser); cb.bench=&bench; cb.now_us=now; cb.accepted=0U; cb.rejected=0U; cb.last_status=0xFFU;
    CzarParser_Feed(&parser,frame,frame_len,on_czar_frame,&cb);
    assert(parser.dispatched_frame_count==1U && cb.accepted==1U && cb.rejected==0U);
    assert(bench.occupied!=0U);

    assert(RobotMotionBench_ProcessWithTrace(&bench,fake_clock,NULL,&now,NULL,NULL)==1U);
    assert(RobotMotionBench_IsProcessed(&bench)!=0U);
    assert(RobotMotionBench_GetResponse(&bench,&response_request,&response_payload,&response_len)==1U);
    assert(response_request!=NULL && response_request->session_id==TEST_SESSION_ID);
    assert(response_request->sequence==1U);
    assert(bench.control_dispatcher.last_command_valid!=0U);
    assert(bench.control_dispatcher.last_command_result!=ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);

    RobotMotionController_Step(&controller,now);
    assert(fake.apply_count==0U);
    assert(RobotMotionController_GetState(&controller)==ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(bench.control_dispatcher.motion_controller_ready==0U);
}
static void test_positive_czar_arm_motion_and_stop_path(void)
{
    CzarParser parser;
    RobotMotionBench bench;
    RobotMotionController controller;
    RobotMotionControllerConfig config = {1500000U,1000000U,500U,120,600,100,100,400,1U};
    FakePlatform fake = {0U,0U,0,0,1U};
    CallbackContext cb;
    RobotControlHeartbeat heartbeat;
    RobotControlMotionStatus motion_status;
    uint8_t app[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t n = 0U;

    RobotMotionBench_Init(&bench);
    assert(RobotMotionController_Init(&controller,&bench.control_dispatcher,
                                      &fake_ops,&fake,&config)==1U);
    memset(&cb,0,sizeof(cb)); cb.bench=&bench; cb.controller=&controller;
    RobotMotionBench_SetControlHandler(&bench,control_handler,&cb);

    memset(&heartbeat,0,sizeof(heartbeat));
    heartbeat.message_id=1U; heartbeat.heartbeat_counter=1U;
    assert(RobotControlLinkV1_EncodeHeartbeat(&heartbeat,app,sizeof(app),&n)==ROBOT_MOTION_STATUS_OK);
    submit_and_process(&parser,&bench,&cb,app,n,1000U);
    assert(bench.control_dispatcher.heartbeat_seen==1U);
    RobotMotionBench_Complete(&bench);

    n=make_arm_payload(app,2U,10U,1U);
    submit_and_process(&parser,&bench,&cb,app,n,1100U);
    assert(bench.response_payload_len==32U && bench.response_payload[21U]==1U);
    assert(controller.armed==1U && controller.state==ROBOT_MOTION_CONTROLLER_READY);
    assert(bench.control_dispatcher.motion_controller_ready==1U);
    RobotMotionBench_Complete(&bench);

    n=make_command_id(app,41U,ROBOT_CONTROL_COMMAND_SET_MOTION);
    submit_and_process(&parser,&bench,&cb,app,n,1200U);
    assert(bench.control_dispatcher.last_command_result==ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    assert(RobotControlLinkV1_DecodeMotionStatus(bench.response_payload,
           bench.response_payload_len,&motion_status)==ROBOT_MOTION_STATUS_OK);
    assert(motion_status.command_result==ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    RobotMotionBench_Complete(&bench);

    fake.stopped=0U;
    RobotMotionController_Step(&controller,1300U);
    assert(fake.apply_count==1U && fake.last_linear==80 && fake.last_angular==-40);
    assert(controller.state==ROBOT_MOTION_CONTROLLER_MOVING);
    assert(controller.active_command_id==41U);

    heartbeat.message_id=3U; heartbeat.heartbeat_counter=2U;
    assert(RobotControlLinkV1_EncodeHeartbeat(&heartbeat,app,sizeof(app),&n)==ROBOT_MOTION_STATUS_OK);
    submit_and_process(&parser,&bench,&cb,app,n,1400U);
    assert(RobotControlLinkV1_DecodeMotionStatus(bench.response_payload,
           bench.response_payload_len,&motion_status)==ROBOT_MOTION_STATUS_OK);
    assert(motion_status.motion_state==ROBOT_CONTROL_STATE_MOVING);
    assert(motion_status.active_command_id==41U);
    RobotMotionBench_Complete(&bench);

    n=make_command_id(app,42U,ROBOT_CONTROL_COMMAND_STOP);
    submit_and_process(&parser,&bench,&cb,app,n,1500U);
    assert(bench.control_dispatcher.stop_slot.valid==1U);
    RobotMotionBench_Complete(&bench);
    RobotMotionController_Step(&controller,1600U);
    assert(fake.stop_count==1U && controller.state==ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(controller.armed==1U);
    assert(bench.control_dispatcher.motion_controller_ready==1U);

    /* STOP completion retains authority but does not restart motion by itself. */
    fake.stopped=1U;
    RobotMotionController_Step(&controller,1700U);
    assert(controller.state==ROBOT_MOTION_CONTROLLER_STOPPED);
    assert(controller.stop_request_active==0U);
    assert(controller.armed==1U);
    assert(bench.control_dispatcher.motion_controller_ready==1U);
    assert(fake.apply_count==1U);

    /* Only a fresh bounded SET_MOTION may start the next movement. */
    n=make_command_id(app,43U,ROBOT_CONTROL_COMMAND_SET_MOTION);
    submit_and_process(&parser,&bench,&cb,app,n,1800U);
    assert(bench.control_dispatcher.last_command_result==ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED);
    RobotMotionBench_Complete(&bench);
    RobotMotionController_Step(&controller,1900U);
    assert(fake.apply_count==2U);
    assert(controller.state==ROBOT_MOTION_CONTROLLER_MOVING);
    assert(controller.armed==1U);
}

static void test_bad_crc_is_returned_as_transport_error_without_application_dispatch(void)
{
    CzarParser parser; RobotMotionBench bench; CallbackContext cb;
    uint8_t app[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    uint8_t frame[CZAR_REQUEST_HEADER_SIZE+ROBOT_MOTION_MAX_MESSAGE_SIZE+CZAR_CRC_SIZE];
    size_t n, total; uint32_t now=3000U;
    RobotMotionBench_Init(&bench); n=make_command_id(app, 1U, ROBOT_CONTROL_COMMAND_SET_MOTION); total=make_frame(frame,app,(uint16_t)n);
    frame[total-1U]^=0x80U; CzarParser_Init(&parser);
    cb.bench=&bench; cb.now_us=3000U; cb.accepted=0U; cb.rejected=0U;
    CzarParser_Feed(&parser,frame,total,on_czar_frame,&cb);
    assert(parser.crc_error_count==1U && parser.dispatched_frame_count==1U);
    /* CRC_ERROR is a valid transport-level error transaction: it must reach
     * the bench so firmware can return a CZAR CRC_ERROR response. */
    assert(cb.accepted==1U && cb.rejected==0U);
    assert(cb.last_status==CZAR_STATUS_CRC_ERROR);
    assert(bench.accepted_requests==1U && bench.occupied!=0U);
    assert(bench.request.status==CZAR_STATUS_CRC_ERROR);
    assert(bench.request.payload==NULL && bench.request.payload_len==0U);
    assert(RobotMotionBench_ProcessWithTrace(&bench,fake_clock,NULL,&now,NULL,NULL)==1U);
    assert(RobotMotionBench_IsProcessed(&bench)!=0U);
    assert(bench.response_payload_len==0U);
    assert(bench.control_dispatcher.last_command_valid==0U);
}
int main(void)
{
    test_czar_to_controller_fail_closed();
    test_positive_czar_arm_motion_and_stop_path();
    test_bad_crc_is_returned_as_transport_error_without_application_dispatch();
    puts("ROBOT FIRMWARE MOTION PATH tests: PASS");
    return 0;
}
