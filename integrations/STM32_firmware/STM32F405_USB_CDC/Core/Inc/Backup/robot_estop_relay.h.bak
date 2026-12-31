#ifndef ROBOT_ESTOP_RELAY_H
#define ROBOT_ESTOP_RELAY_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* PC1 drives an external relay-coil driver. LOW=de-energized, HIGH=request permit.
 * The physical E-STOP contact must interrupt coil power independently of MCU.
 * This module provides no contact feedback and is not a certified safety function. */
void RobotEstopRelay_Init(void);
void RobotEstopRelay_Disable(void);
uint8_t RobotEstopRelay_RequestPermit(uint8_t local_arm_valid,
                                      uint8_t safety_interlocks_ok);
uint8_t RobotEstopRelay_IsPermitRequested(void);
#ifdef __cplusplus
}
#endif
#endif
