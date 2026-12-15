#include "robot_estop_relay.h"
#include "main.h"
static uint8_t relay_permit_requested;
void RobotEstopRelay_Init(void){ RobotEstopRelay_Disable(); }
void RobotEstopRelay_Disable(void){
  relay_permit_requested=0U;
  HAL_GPIO_WritePin(ESTOP_RELAY_EN_GPIO_Port,ESTOP_RELAY_EN_Pin,GPIO_PIN_RESET);
}
uint8_t RobotEstopRelay_RequestPermit(uint8_t local_arm_valid,uint8_t safety_interlocks_ok){
  if((local_arm_valid==0U)||(safety_interlocks_ok==0U)){RobotEstopRelay_Disable();return 0U;}
  HAL_GPIO_WritePin(ESTOP_RELAY_EN_GPIO_Port,ESTOP_RELAY_EN_Pin,GPIO_PIN_SET);
  relay_permit_requested=1U;
  return 1U;
}
uint8_t RobotEstopRelay_IsPermitRequested(void){return relay_permit_requested;}
