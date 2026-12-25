#include "robot_traction_startup_duty_v1.h"
#include "robot_motion_payload_v1.h"
#include <string.h>
static uint16_t get16(const uint8_t*p){return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static uint32_t get32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t*p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint8_t header_ok(const uint8_t*p,size_t n,uint8_t type,uint16_t body){
 if(p==NULL||n!=(size_t)12U+body||p[0]!=ROBOT_MOTION_SCHEMA_VERSION||p[1]!=type||
 p[2]!=0U||p[3]!=0U||get16(p+4U)!=body||p[6]!=0U||p[7]!=0U)return 0U;
 return 1U;
}
static uint8_t reason_ok(uint8_t r){return (r<=ROBOT_TRACTION_STARTUP_DUTY_REASON_PLATFORM_FAULT||r==0xFFU)?1U:0U;}
static uint8_t fields_ok(const RobotTractionStartupDutyV1Response*r){
 if(r->result>1U||!reason_ok(r->reason)||r->controller_state>5U||r->armed>1U||
 r->requested_left_permille>1000U||r->requested_right_permille>1000U||
 r->applied_left_permille>1000U||r->applied_right_permille>1000U||
 (r->result==1U&&r->reason!=0U)||(r->result==0U&&r->reason==0U))return 0U;
 return 1U;
}
uint8_t RobotTractionStartupDutyV1_DecodeCommand(const uint8_t*p,size_t n,RobotTractionStartupDutyV1Command*out){
 RobotTractionStartupDutyV1Command c;
 if(out==NULL||!header_ok(p,n,0x1DU,8U))return 0U;
 c.message_id=get32(p+8U);c.request_id=get32(p+12U);c.left_permille=get16(p+16U);c.right_permille=get16(p+18U);
 if(c.left_permille>1000U||c.right_permille>1000U)return 0U;*out=c;return 1U;
}
uint8_t RobotTractionStartupDutyV1_EncodeResponse(const RobotTractionStartupDutyV1Response*r,uint8_t*out,size_t cap,size_t*len){
 if(r==NULL||out==NULL||len==NULL||cap<36U||!fields_ok(r))return 0U;
 memset(out,0,36U);out[0]=ROBOT_MOTION_SCHEMA_VERSION;out[1]=0x1EU;put16(out+4U,24U);
 put32(out+8U,r->message_id);put32(out+12U,r->in_reply_to_message_id);put32(out+16U,r->request_id);
 out[20]=r->result;out[21]=r->reason;out[22]=r->controller_state;out[23]=r->armed;
 put16(out+24U,r->requested_left_permille);put16(out+26U,r->requested_right_permille);
 put16(out+28U,r->applied_left_permille);put16(out+30U,r->applied_right_permille);put32(out+32U,r->fault_flags);
 *len=36U;return 1U;
}
uint8_t RobotTractionStartupDutyV1_DecodeResponse(const uint8_t*p,size_t n,RobotTractionStartupDutyV1Response*out){
 RobotTractionStartupDutyV1Response r;
 if(out==NULL||!header_ok(p,n,0x1EU,24U))return 0U;memset(&r,0,sizeof(r));
 r.message_id=get32(p+8U);r.in_reply_to_message_id=get32(p+12U);r.request_id=get32(p+16U);
 r.result=p[20];r.reason=p[21];r.controller_state=p[22];r.armed=p[23];
 r.requested_left_permille=get16(p+24U);r.requested_right_permille=get16(p+26U);
 r.applied_left_permille=get16(p+28U);r.applied_right_permille=get16(p+30U);r.fault_flags=get32(p+32U);
 if(!fields_ok(&r))return 0U;*out=r;return 1U;
}
