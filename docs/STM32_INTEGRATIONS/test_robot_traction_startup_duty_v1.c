#include "robot_traction_startup_duty_v1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const uint8_t cmd[20]={1,0x1D,0,0,8,0,0,0,0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,0xFA,0,0x6B,3};
static const uint8_t rsp[36]={1,0x1E,0,0,0x18,0,0,0,9,0,0,0,0x44,0x33,0x22,0x11,0x88,0x77,0x66,0x55,1,0,0,0,0xFA,0,0x6B,3,0xFA,0,0x6B,3,0,0,0,0};
int main(void){
 RobotTractionStartupDutyV1Command c;RobotTractionStartupDutyV1Response r;uint8_t out[36];size_t n=0;
 assert(RobotTractionStartupDutyV1_DecodeCommand(cmd,sizeof(cmd),&c)==1U);
 assert(c.message_id==0x11223344UL&&c.request_id==0x55667788UL&&c.left_permille==250U&&c.right_permille==875U);
 assert(RobotTractionStartupDutyV1_DecodeResponse(rsp,sizeof(rsp),&r)==1U);
 assert(r.in_reply_to_message_id==0x11223344UL&&r.request_id==0x55667788UL);
 assert(RobotTractionStartupDutyV1_EncodeResponse(&r,out,sizeof(out),&n)==1U&&n==36U);
 assert(memcmp(out,rsp,sizeof(rsp))==0);
 {uint8_t bad[20];memcpy(bad,cmd,20);bad[16]=0xE9;bad[17]=3;assert(!RobotTractionStartupDutyV1_DecodeCommand(bad,20,&c));}
 puts("TRACTION STARTUP DUTY V1 codec tests: PASS");return 0;
}
