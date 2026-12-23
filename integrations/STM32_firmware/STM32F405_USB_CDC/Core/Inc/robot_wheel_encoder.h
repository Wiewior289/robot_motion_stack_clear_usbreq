#ifndef ROBOT_WHEEL_ENCODER_H
#define ROBOT_WHEEL_ENCODER_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_WHEEL_ENCODER_LEFT = 0U,
    ROBOT_WHEEL_ENCODER_RIGHT = 1U
} RobotWheelEncoderId;

typedef struct
{
    uint32_t pulse_count[2];
    uint32_t pulse_period_us[2];
    uint32_t last_edge_timestamp_us[2];
    uint8_t edge_seen[2];
    uint8_t capture_active;
    uint32_t snapshot_timestamp_us;
} RobotWheelEncoderSnapshot;

typedef struct
{
    TIM_HandleTypeDef *timer;
    volatile uint32_t pulse_count[2];
    volatile uint32_t last_capture_ticks[2];
    volatile uint32_t pulse_period_us[2];
    volatile uint32_t last_edge_timestamp_us[2];
    volatile uint8_t edge_seen[2];
    volatile uint8_t initialized;
    volatile uint8_t capture_active;
} RobotWheelEncoder;

/* Starts TIM5 CH1/CH2 falling-edge input capture interrupts. */
uint8_t RobotWheelEncoder_Init(RobotWheelEncoder *encoder,
                               TIM_HandleTypeDef *timer);
void RobotWheelEncoder_DeInit(RobotWheelEncoder *encoder);

uint8_t RobotWheelEncoder_GetSnapshot(
    const RobotWheelEncoder *encoder,
    RobotWheelEncoderSnapshot *out_snapshot);

/* HAL callback implemented by this module for the single TIM5 owner. */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim);

#ifdef __cplusplus
}
#endif

#endif
