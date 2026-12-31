#ifndef ROBOT_SERVICE_STAGE_TIMING_H
#define ROBOT_SERVICE_STAGE_TIMING_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_SERVICE_STAGE_CONTROL_SCHEDULER_BLOCK = 1U,
    ROBOT_SERVICE_STAGE_ENCODER_FEEDBACK_UPDATE,
    ROBOT_SERVICE_STAGE_MOTION_CONTROLLER_STEP,
    ROBOT_SERVICE_STAGE_TRACTION_ADAPTER_SERVICE,
    ROBOT_SERVICE_STAGE_SCHEDULER_FAULT_STOP_SERVICE,
    ROBOT_SERVICE_STAGE_PERIPHERAL_SERVICE,
    ROBOT_SERVICE_STAGE_LED_SERVICE,
    ROBOT_SERVICE_STAGE_CZAR_TX_PUMP,
    ROBOT_SERVICE_STAGE_CZAR_RX_PARSE,
    ROBOT_SERVICE_STAGE_I2C_TRANSPORT_SERVICE,
    ROBOT_SERVICE_STAGE_LCD_OBSERVE_SOURCES,
    ROBOT_SERVICE_STAGE_LCD_RENDERER_SERVICE,
    ROBOT_SERVICE_STAGE_LCD2004_SERVICE,
    ROBOT_SERVICE_STAGE_COUNT = ROBOT_SERVICE_STAGE_LCD2004_SERVICE
} RobotServiceStageId;

typedef struct
{
    uint32_t last_duration_us;
    uint32_t max_duration_us;
    uint32_t sample_count;
} RobotServiceStageTimingStats;

typedef struct
{
    RobotServiceStageTimingStats stage[ROBOT_SERVICE_STAGE_COUNT + 1U];
} RobotServiceStageTimingProbe;

void RobotServiceStageTiming_Init(RobotServiceStageTimingProbe *probe);
uint8_t RobotServiceStageTiming_Record(
    RobotServiceStageTimingProbe *probe,
    RobotServiceStageId stage,
    uint32_t duration_us);
uint8_t RobotServiceStageTiming_Take(
    RobotServiceStageTimingProbe *probe,
    RobotServiceStageId stage,
    RobotServiceStageTimingStats *out_stats);

#ifdef __cplusplus
}
#endif

#endif
