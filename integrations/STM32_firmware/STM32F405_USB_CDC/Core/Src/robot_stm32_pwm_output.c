#include "robot_stm32_pwm_output.h"

#include "robot_pwm_duty.h"

#include <string.h>

static uint8_t channel_is_valid(uint32_t channel)
{
    return ((channel == TIM_CHANNEL_1) ||
            (channel == TIM_CHANNEL_2) ||
            (channel == TIM_CHANNEL_3) ||
            (channel == TIM_CHANNEL_4)) ? 1U : 0U;
}

static uint8_t timer_configuration_unchanged(
    const RobotStm32PwmOutput *output)
{
    return ((output != NULL) && (output->timer != NULL) &&
            (output->timer->Instance != NULL) &&
            (__HAL_TIM_GET_AUTORELOAD(output->timer) == output->autoreload)) ?
           1U : 0U;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_Init(
    RobotStm32PwmOutput *output,
    TIM_HandleTypeDef *timer,
    uint32_t channel)
{
    uint32_t zero_compare;
    uint32_t autoreload;

    if ((output == NULL) || (timer == NULL) || (timer->Instance == NULL))
        return ROBOT_STM32_PWM_OUTPUT_BAD_ARGUMENT;

    if (channel_is_valid(channel) == 0U)
        return ROBOT_STM32_PWM_OUTPUT_BAD_CHANNEL;

    autoreload = __HAL_TIM_GET_AUTORELOAD(timer);
    if (RobotPwmDuty_ComputeCompare(autoreload, 0U, &zero_compare) == 0U)
        return ROBOT_STM32_PWM_OUTPUT_BAD_PERIOD;

    (void)memset(output, 0, sizeof(*output));
    output->timer = timer;
    output->channel = channel;
    output->autoreload = autoreload;
    output->configured = 1U;

    /* No channel start here: binding a driver must not energize an output. */
    __HAL_TIM_SET_COMPARE(timer, channel, zero_compare);
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_StartZero(
    RobotStm32PwmOutput *output)
{
    if ((output == NULL) || (output->configured == 0U) ||
        (timer_configuration_unchanged(output) == 0U))
        return ROBOT_STM32_PWM_OUTPUT_BAD_STATE;

    if (output->running != 0U)
        return ROBOT_STM32_PWM_OUTPUT_OK;

    __HAL_TIM_SET_COMPARE(output->timer, output->channel, 0U);
    if (HAL_TIM_PWM_Start(output->timer, output->channel) != HAL_OK)
    {
        __HAL_TIM_SET_COMPARE(output->timer, output->channel, 0U);
        return ROBOT_STM32_PWM_OUTPUT_HAL_ERROR;
    }

    output->running = 1U;
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_SetDutyPermille(
    RobotStm32PwmOutput *output,
    uint16_t duty_permille)
{
    uint32_t compare;

    if ((output == NULL) || (output->configured == 0U) ||
        (output->running == 0U) ||
        (timer_configuration_unchanged(output) == 0U))
        return ROBOT_STM32_PWM_OUTPUT_BAD_STATE;

    if (RobotPwmDuty_ComputeCompare(output->autoreload,
                                    duty_permille,
                                    &compare) == 0U)
        return ROBOT_STM32_PWM_OUTPUT_BAD_ARGUMENT;

    __HAL_TIM_SET_COMPARE(output->timer, output->channel, compare);
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_Stop(
    RobotStm32PwmOutput *output)
{
    if ((output == NULL) || (output->configured == 0U) ||
        (output->timer == NULL) || (output->timer->Instance == NULL))
        return ROBOT_STM32_PWM_OUTPUT_BAD_STATE;

    __HAL_TIM_SET_COMPARE(output->timer, output->channel, 0U);
    if (output->running == 0U)
        return ROBOT_STM32_PWM_OUTPUT_OK;

    if (HAL_TIM_PWM_Stop(output->timer, output->channel) != HAL_OK)
        return ROBOT_STM32_PWM_OUTPUT_HAL_ERROR;

    output->running = 0U;
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

uint8_t RobotStm32PwmOutput_IsRunning(
    const RobotStm32PwmOutput *output)
{
    return ((output != NULL) && (output->configured != 0U) &&
            (output->running != 0U)) ? 1U : 0U;
}
