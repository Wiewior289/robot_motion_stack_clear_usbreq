#ifndef ROBOT_FIRMWARE_APP_H
#define ROBOT_FIRMWARE_APP_H

#include <stdint.h>
#include "robot_service_timing_probe.h"
#include "robot_motion_controller.h"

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

#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
uint8_t RobotFirmwareApp_HostTestInit(
    const RobotMotionPlatformOps *platform_ops, void *platform_context);
RobotMotionControllerState RobotFirmwareApp_HostTestGetMotionState(void);
uint8_t RobotFirmwareApp_HostTestIsArmed(void);
uint8_t RobotFirmwareApp_HostTestGetRelayPermit(void);
uint8_t RobotFirmwareApp_HostTestGetStopActive(void);
uint8_t RobotFirmwareApp_HostTestGetMotionControllerReady(void);
uint8_t RobotFirmwareApp_HostTestGetStopSlotValid(void);
uint8_t RobotFirmwareApp_HostTestGetSessionChangePending(void);
uint8_t RobotFirmwareApp_HostTestFeedCzarBytes(const uint8_t *bytes,
                                               uint16_t length);
#endif

#ifdef __cplusplus
}
#endif

#endif /* ROBOT_FIRMWARE_APP_H */
