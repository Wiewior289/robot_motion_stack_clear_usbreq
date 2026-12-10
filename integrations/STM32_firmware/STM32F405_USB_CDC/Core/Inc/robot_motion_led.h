#ifndef ROBOT_MOTION_LED_H
#define ROBOT_MOTION_LED_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void RobotMotionLed_Init(void);
uint8_t RobotMotionLed_Schedule(uint8_t action, uint32_t now_us);
void RobotMotionLed_Service(uint32_t now_us);

#ifdef __cplusplus
}
#endif

#endif
