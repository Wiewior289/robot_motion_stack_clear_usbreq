#include "robot_wheel_encoder.h"

#include "tim.h"

#include <string.h>

static RobotWheelEncoder * volatile active_encoder;

static void record_edge(RobotWheelEncoder *encoder,
                       uint8_t wheel,
                       uint32_t captured_ticks)
{
    uint32_t now_us = __HAL_TIM_GET_COUNTER(&htim2);

    if (encoder->edge_seen[wheel] != 0U)
    {
        /* Unsigned subtraction handles the 32-bit TIM5 counter wrap. */
        encoder->pulse_period_us[wheel] =
            captured_ticks - encoder->last_capture_ticks[wheel];
    }
    else
    {
        encoder->edge_seen[wheel] = 1U;
        encoder->pulse_period_us[wheel] = 0U;
    }

    encoder->last_capture_ticks[wheel] = captured_ticks;
    encoder->last_edge_timestamp_us[wheel] = now_us;
    encoder->pulse_count[wheel]++;
}

uint8_t RobotWheelEncoder_Init(RobotWheelEncoder *encoder,
                               TIM_HandleTypeDef *timer)
{
    if ((encoder == NULL) || (timer == NULL) ||
        (timer->Instance != TIM5) || (active_encoder != NULL))
        return 0U;

    (void)memset(encoder, 0, sizeof(*encoder));
    encoder->timer = timer;
    /*
     * The HAL enables each capture interrupt separately. Keep callback
     * admission closed until both channels have started successfully.
     */
    encoder->capture_active = 0U;
    encoder->initialized = 1U;
    active_encoder = encoder;

    if (HAL_TIM_IC_Start_IT(timer, TIM_CHANNEL_1) != HAL_OK)
    {
        active_encoder = NULL;
        encoder->initialized = 0U;
        return 0U;
    }

    if (HAL_TIM_IC_Start_IT(timer, TIM_CHANNEL_2) != HAL_OK)
    {
        /* Keep callback admission closed throughout the CH1 rollback. */
        encoder->capture_active = 0U;
        (void)HAL_TIM_IC_Stop_IT(timer, TIM_CHANNEL_1);
        active_encoder = NULL;
        encoder->initialized = 0U;
        return 0U;
    }

    encoder->capture_active = 1U;
    return 1U;
}

void RobotWheelEncoder_DeInit(RobotWheelEncoder *encoder)
{
    if ((encoder == NULL) || (encoder->initialized == 0U))
        return;

    /*
     * Close callback admission before disabling either interrupt source.
     * On the single-core Cortex-M, an already-running ISR completes before
     * this thread resumes; pending callbacks observe capture_active == 0.
     */
    encoder->capture_active = 0U;

    if (encoder->timer != NULL)
    {
        (void)HAL_TIM_IC_Stop_IT(encoder->timer, TIM_CHANNEL_1);
        (void)HAL_TIM_IC_Stop_IT(encoder->timer, TIM_CHANNEL_2);
    }

    if (active_encoder == encoder)
        active_encoder = NULL;

    encoder->initialized = 0U;
}

uint8_t RobotWheelEncoder_GetSnapshot(
    const RobotWheelEncoder *encoder,
    RobotWheelEncoderSnapshot *out_snapshot)
{
    uint32_t primask;

    if ((encoder == NULL) || (out_snapshot == NULL) ||
        (encoder->initialized == 0U))
        return 0U;

    primask = __get_PRIMASK();
    __disable_irq();

    out_snapshot->pulse_count[ROBOT_WHEEL_ENCODER_LEFT] =
        encoder->pulse_count[ROBOT_WHEEL_ENCODER_LEFT];
    out_snapshot->pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] =
        encoder->pulse_count[ROBOT_WHEEL_ENCODER_RIGHT];
    out_snapshot->pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT] =
        encoder->pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT];
    out_snapshot->pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT] =
        encoder->pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT];
    out_snapshot->last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT] =
        encoder->last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT];
    out_snapshot->last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT] =
        encoder->last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT];
    out_snapshot->edge_seen[ROBOT_WHEEL_ENCODER_LEFT] =
        encoder->edge_seen[ROBOT_WHEEL_ENCODER_LEFT];
    out_snapshot->edge_seen[ROBOT_WHEEL_ENCODER_RIGHT] =
        encoder->edge_seen[ROBOT_WHEEL_ENCODER_RIGHT];
    out_snapshot->capture_active = encoder->capture_active;
    /* Timestamp belongs to the same interrupt-masked left+right snapshot. */
    out_snapshot->snapshot_timestamp_us = __HAL_TIM_GET_COUNTER(&htim2);

    if (primask == 0U)
        __enable_irq();

    return 1U;
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    uint32_t active_channel;
    uint32_t captured_ticks;

    if ((active_encoder == NULL) ||
        (active_encoder->initialized == 0U) ||
        (active_encoder->capture_active == 0U) ||
        (htim != active_encoder->timer))
        return;

    active_channel = HAL_TIM_GetActiveChannel(htim);
    if (active_channel == HAL_TIM_ACTIVE_CHANNEL_1)
    {
        captured_ticks = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1);
        record_edge(active_encoder, ROBOT_WHEEL_ENCODER_LEFT, captured_ticks);
    }
    else if (active_channel == HAL_TIM_ACTIVE_CHANNEL_2)
    {
        captured_ticks = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);
        record_edge(active_encoder, ROBOT_WHEEL_ENCODER_RIGHT, captured_ticks);
    }
}
