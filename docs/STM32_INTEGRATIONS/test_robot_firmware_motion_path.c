#include "czar_protocol.h"
#include "robot_motion_bench.h"
#include "robot_motion_controller.h"
#include "robot_control_link_v1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TEST_SESSION_ID 0x12345678UL

typedef struct { uint32_t apply_count; } FakePlatform;
typedef struct {
    RobotMotionBench *bench;
    uint32_t now_us, accepted, rejected;
    uint8_t last_status;
} CallbackContext;

static RobotMotionPlatformResult fake_read(void *context, RobotMotionPlatformFeedback *out)
{
    (void)context; memset(out, 0, sizeof(*out)); out->stopped = 1U;
    return ROBOT_MOTION_PLATFORM_OK;
}
static RobotMotionPlatformResult fake_apply(void *context, int32_t linear, int32_t angular)
{
    FakePlatform *fake = (FakePlatform *)context;
    (void)linear; (void)angular; fake->apply_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}
static RobotMotionPlatformResult fake_stop(void *context)
{
    (void)context; return ROBOT_MOTION_PLATFORM_OK;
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
static size_t make_command(uint8_t *payload)
{
    RobotControlMotionCommand c; size_t n=0U; memset(&c,0,sizeof(c));
    c.message_id=7U; c.command_id=1U; c.command_code=ROBOT_CONTROL_COMMAND_SET_MOTION;
    c.linear_velocity_mm_s=180; c.angular_velocity_mrad_s=-40; c.valid_for_ms=250U;
    assert(RobotControlLinkV1_EncodeMotionCommand(&c,payload,ROBOT_MOTION_MAX_MESSAGE_SIZE,&n)==ROBOT_MOTION_STATUS_OK);
    return n;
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

    app_len=make_command(app); frame_len=make_frame(frame,app,(uint16_t)app_len);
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
static void test_bad_crc_is_returned_as_transport_error_without_application_dispatch(void)
{
    CzarParser parser; RobotMotionBench bench; CallbackContext cb;
    uint8_t app[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    uint8_t frame[CZAR_REQUEST_HEADER_SIZE+ROBOT_MOTION_MAX_MESSAGE_SIZE+CZAR_CRC_SIZE];
    size_t n, total; uint32_t now=3000U;
    RobotMotionBench_Init(&bench); n=make_command(app); total=make_frame(frame,app,(uint16_t)n);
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
    test_bad_crc_is_returned_as_transport_error_without_application_dispatch();
    puts("ROBOT FIRMWARE MOTION PATH tests: PASS");
    return 0;
}
