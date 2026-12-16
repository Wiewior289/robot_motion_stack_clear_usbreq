#ifndef ROBOT_FIRMWARE_APP_H
#define ROBOT_FIRMWARE_APP_H

#include <stdint.h>
#include "robot_service_timing_probe.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Application glue kept outside CubeMX-generated main.c.
 * These entry points are called only from main.c USER CODE sections.
 */
void RobotFirmwareApp_PreInit(void);
void RobotFirmwareApp_Init(void);
void RobotFirmwareApp_Service(void);
uint8_t RobotFirmwareApp_GetServiceTimingSnapshot(
    RobotServiceTimingProbeSnapshot *out_snapshot);
uint8_t RobotFirmwareApp_ResetServiceTimingSnapshot(void);

#ifdef __cplusplus
}
#endif

#endif /* ROBOT_FIRMWARE_APP_H */
