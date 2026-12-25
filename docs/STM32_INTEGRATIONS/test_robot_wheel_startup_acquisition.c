#include "robot_wheel_startup_acquisition.h"
#include <assert.h>
#include <stdio.h>
static RobotWheelStartupAcquisitionConfig cfg(void){RobotWheelStartupAcquisitionConfig c={400U,100000U,80000U};return c;}
static void test_progression(void){
 RobotWheelStartupAcquisition s={0};RobotWheelStartupAcquisitionConfig c=cfg();
 assert(RobotWheelStartupAcquisition_Begin(&s,&c,10U,1000U));
 assert(RobotWheelStartupAcquisition_Update(&s,&c,10U,0U,2000U)==ROBOT_WHEEL_STARTUP_OK);
 assert(s.status==ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE);
 assert(RobotWheelStartupAcquisition_Update(&s,&c,11U,0U,3000U)==ROBOT_WHEEL_STARTUP_OK);
 assert(s.status==ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
 assert(RobotWheelStartupAcquisition_Update(&s,&c,12U,0U,12000U)==ROBOT_WHEEL_STARTUP_OK);
 assert(s.status==ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
 assert(RobotWheelStartupAcquisition_Update(&s,&c,12U,1U,13000U)==ROBOT_WHEEL_STARTUP_OK);
 assert(s.status==ROBOT_WHEEL_STARTUP_READY);
}
static void test_timeouts(void){
 RobotWheelStartupAcquisition s={0};RobotWheelStartupAcquisitionConfig c=cfg();
 assert(RobotWheelStartupAcquisition_Begin(&s,&c,0U,1000U));
 assert(RobotWheelStartupAcquisition_Update(&s,&c,0U,0U,101001U)==ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT);
 assert(s.status==ROBOT_WHEEL_STARTUP_FAULT);
 assert(RobotWheelStartupAcquisition_Begin(&s,&c,5U,1000U));
 assert(RobotWheelStartupAcquisition_Update(&s,&c,6U,0U,2000U)==ROBOT_WHEEL_STARTUP_OK);
 assert(RobotWheelStartupAcquisition_Update(&s,&c,6U,0U,82001U)==ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT);
}
static void test_wrap_cancel(void){
 RobotWheelStartupAcquisition s={0};RobotWheelStartupAcquisitionConfig c=cfg();
 assert(RobotWheelStartupAcquisition_Begin(&s,&c,UINT32_MAX,UINT32_MAX-100U));
 assert(RobotWheelStartupAcquisition_Update(&s,&c,0U,0U,UINT32_MAX-50U)==ROBOT_WHEEL_STARTUP_OK);
 assert(s.status==ROBOT_WHEEL_STARTUP_WAIT_PERIOD);
 assert(RobotWheelStartupAcquisition_Update(&s,&c,1U,1U,25U)==ROBOT_WHEEL_STARTUP_OK);
 assert(s.status==ROBOT_WHEEL_STARTUP_READY);
 RobotWheelStartupAcquisition_Cancel(&s);assert(s.status==ROBOT_WHEEL_STARTUP_IDLE);
}
static void test_invalid(void){
 RobotWheelStartupAcquisition s={0};RobotWheelStartupAcquisitionConfig c=cfg();
 c.startup_duty_permille=1001U;assert(!RobotWheelStartupAcquisition_ValidateConfig(&c));
 c=cfg();c.first_edge_timeout_us=0U;assert(!RobotWheelStartupAcquisition_Begin(&s,&c,0U,0U));
}
static void test_zero_duty_does_not_bypass_startup_timeout(void){
 RobotWheelStartupAcquisition s={0};RobotWheelStartupAcquisitionConfig c={0U,100U,100U};
 assert(RobotWheelStartupAcquisition_ValidateConfig(&c));
 assert(RobotWheelStartupAcquisition_Begin(&s,&c,0U,100U));
 assert(RobotWheelStartupAcquisition_Update(&s,&c,0U,0U,201U)==ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT);
 assert(s.status==ROBOT_WHEEL_STARTUP_FAULT);
}
int main(void){test_progression();test_timeouts();test_wrap_cancel();test_invalid();test_zero_duty_does_not_bypass_startup_timeout();puts("ROBOT WHEEL STARTUP ACQUISITION tests: PASS");return 0;}
