#ifndef ROBOT_STM32_PWM_OUTPUT_H
#define ROBOT_STM32_PWM_OUTPUT_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_STM32_PWM_OUTPUT_OK = 0U,
    ROBOT_STM32_PWM_OUTPUT_BAD_ARGUMENT,
    ROBOT_STM32_PWM_OUTPUT_BAD_CHANNEL,
    ROBOT_STM32_PWM_OUTPUT_BAD_PERIOD,
    ROBOT_STM32_PWM_OUTPUT_BAD_STATE,
    ROBOT_STM32_PWM_OUTPUT_HAL_ERROR
} RobotStm32PwmOutputStatus;

typedef struct
{
    TIM_HandleTypeDef *timer;
    uint32_t channel;
    uint32_t autoreload;
    uint8_t configured;
    uint8_t running;
} RobotStm32PwmOutput;

/*
 * Bind an already CubeMX-configured PWM timer channel.
 * This function writes compare=0 but deliberately does not start PWM.
 *
 * The adapter must own the complete timer instance. Do not bind separate
 * RobotStm32PwmOutput objects to channels of the same timer: HAL stop/start
 * operations may affect the shared timer counter/output state.
 */
RobotStm32PwmOutputStatus RobotStm32PwmOutput_Init(
    RobotStm32PwmOutput *output,
    TIM_HandleTypeDef *timer,
    uint32_t channel);

/* Explicitly start the channel with compare=0 (zero duty). */
RobotStm32PwmOutputStatus RobotStm32PwmOutput_StartZero(
    RobotStm32PwmOutput *output);

/* Set duty in permille, 0..1000. Requires a started output. */
RobotStm32PwmOutputStatus RobotStm32PwmOutput_SetDutyPermille(
    RobotStm32PwmOutput *output,
    uint16_t duty_permille);

/* Set compare=0 first, then stop the HAL PWM channel. */
RobotStm32PwmOutputStatus RobotStm32PwmOutput_Stop(
    RobotStm32PwmOutput *output);

uint8_t RobotStm32PwmOutput_IsRunning(
    const RobotStm32PwmOutput *output);

#ifdef __cplusplus
}
#endif

#endif
