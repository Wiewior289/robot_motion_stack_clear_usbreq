#include "robot_application_router.h"
#include "robot_control_link_v1.h"
#include "robot_motion_config_v1.h"
#include "robot_motion_result_v2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void make_header(uint8_t p[ROBOT_MOTION_HEADER_SIZE],uint8_t type,uint16_t body)
{
    memset(p,0,ROBOT_MOTION_HEADER_SIZE);
    p[0]=ROBOT_MOTION_SCHEMA_VERSION; p[1]=type;
    p[4]=(uint8_t)body; p[5]=(uint8_t)(body>>8); p[8]=1U;
}

static void test_request_routes(void)
{
    static const struct { uint8_t type; RobotApplicationRoute route; } cases[]={
        {ROBOT_MOTION_TYPE_IMU_BATCH,ROBOT_APPLICATION_ROUTE_IMU_BATCH},
        {ROBOT_MOTION_TYPE_CONFIG_COMMAND,ROBOT_APPLICATION_ROUTE_CONFIG_COMMAND},
        {ROBOT_CONTROL_TYPE_HEARTBEAT,ROBOT_APPLICATION_ROUTE_HEARTBEAT},
        {ROBOT_CONTROL_TYPE_MOTION_COMMAND,ROBOT_APPLICATION_ROUTE_MOTION_COMMAND},
        {ROBOT_CONTROL_TYPE_PERIPHERAL_COMMAND,ROBOT_APPLICATION_ROUTE_PERIPHERAL_COMMAND},
        {ROBOT_CONTROL_TYPE_DRIVE_PRESET,ROBOT_APPLICATION_ROUTE_DRIVE_PRESET},
        {ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY_REQUEST,ROBOT_APPLICATION_ROUTE_PLATFORM_TELEMETRY_REQUEST},
        {ROBOT_APPLICATION_TYPE_SERVICE_TIMING_REQUEST,ROBOT_APPLICATION_ROUTE_SERVICE_TIMING_REQUEST},
        {ROBOT_APPLICATION_TYPE_MOTION_DIAGNOSTIC_REQUEST,ROBOT_APPLICATION_ROUTE_MOTION_DIAGNOSTIC_REQUEST},
        {ROBOT_APPLICATION_TYPE_TRACTION_STARTUP_DUTY_COMMAND,ROBOT_APPLICATION_ROUTE_TRACTION_STARTUP_DUTY_COMMAND}
    };
    uint8_t p[ROBOT_MOTION_HEADER_SIZE]; RobotApplicationRoute r; size_t i;
    for(i=0U;i<sizeof(cases)/sizeof(cases[0]);i++){
        make_header(p,cases[i].type,0U);
        assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_OK);
        assert(r==cases[i].route);
    }
}

static void test_response_and_reserved_routes(void)
{
    static const uint8_t types[]={
        ROBOT_MOTION_TYPE_MOTION_RESULT,ROBOT_CONTROL_TYPE_MOTION_STATUS,
        ROBOT_CONTROL_TYPE_PERIPHERAL_STATUS,ROBOT_APPLICATION_TYPE_PLATFORM_TELEMETRY,
        ROBOT_MOTION_TYPE_CONFIG_RESPONSE,ROBOT_MOTION_TYPE_MOTION_RESULT_V2,
        ROBOT_MOTION_TYPE_MOTION_RESULT_V2_DIAGNOSTIC,
        ROBOT_APPLICATION_TYPE_SERVICE_TIMING_RESPONSE,
        ROBOT_APPLICATION_TYPE_MOTION_DIAGNOSTIC_RESPONSE,
        ROBOT_APPLICATION_TYPE_TRACTION_STARTUP_DUTY_RESPONSE
    };
    uint8_t p[ROBOT_MOTION_HEADER_SIZE]; RobotApplicationRoute r; size_t i;
    for(i=0U;i<sizeof(types);i++){
        make_header(p,types[i],0U);
        assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_OK);
        assert(r==ROBOT_APPLICATION_ROUTE_RESPONSE_ONLY);
    }
    make_header(p,ROBOT_APPLICATION_TYPE_VISION_EVENT,0U);
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_OK);
    assert(r==ROBOT_APPLICATION_ROUTE_RESERVED);
}

static void test_header_validation(void)
{
    uint8_t p[ROBOT_MOTION_HEADER_SIZE]; RobotApplicationRoute r;
    make_header(p,ROBOT_MOTION_TYPE_IMU_BATCH,0U); p[0]=2U;
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION);
    make_header(p,ROBOT_MOTION_TYPE_IMU_BATCH,0U); p[2]=1U;
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_BAD_HEADER);
    make_header(p,ROBOT_MOTION_TYPE_IMU_BATCH,0U); p[3]=1U;
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_BAD_HEADER);
    make_header(p,ROBOT_MOTION_TYPE_IMU_BATCH,0U); p[6]=1U;
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_BAD_HEADER);
    make_header(p,ROBOT_MOTION_TYPE_IMU_BATCH,1U);
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_BAD_LENGTH);
    make_header(p,0x7FU,0U);
    assert(RobotApplicationRouter_Classify(p,sizeof(p),&r)==ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE);
    assert(r==ROBOT_APPLICATION_ROUTE_UNSUPPORTED);
    make_header(p,ROBOT_MOTION_TYPE_IMU_BATCH,0U);
    assert(RobotApplicationRouter_Classify(p,sizeof(p)-1U,&r)==ROBOT_MOTION_STATUS_BAD_LENGTH);
    assert(RobotApplicationRouter_Classify(p,ROBOT_MOTION_MAX_MESSAGE_SIZE+1U,&r)==ROBOT_MOTION_STATUS_BAD_LENGTH);
    assert(RobotApplicationRouter_Classify(NULL,sizeof(p),&r)==ROBOT_MOTION_STATUS_BAD_ARGUMENT);
    assert(RobotApplicationRouter_Classify(p,sizeof(p),NULL)==ROBOT_MOTION_STATUS_BAD_ARGUMENT);
}

int main(void)
{
    test_request_routes(); test_response_and_reserved_routes(); test_header_validation();
    puts("ROBOT APPLICATION ROUTER tests: PASS"); return 0;
}
