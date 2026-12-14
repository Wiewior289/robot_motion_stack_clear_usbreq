#include "robot_motion_led.h"

#include "stm32f4xx_hal.h"
#include "robot_motion_payload_v1.h"
#define ROBOT_MOTION_LED_TRIPLE_PULSE_INTERNAL 0x03U

#define MOTION_LED_PORT GPIOB
#define MOTION_LED_PIN GPIO_PIN_2
#define MOTION_LED_ACTIVE GPIO_PIN_SET
#define MOTION_LED_INACTIVE GPIO_PIN_RESET
#define MOTION_LED_PULSE_US 100000UL
#define MOTION_LED_GAP_US   100000UL

typedef enum
{
    LED_STATE_IDLE = 0U,
    LED_STATE_ON,
    LED_STATE_GAP
} LedState;

static LedState led_state = LED_STATE_IDLE;
static uint8_t pulses_remaining = 0U;
static uint32_t deadline_us = 0U;

static void led_write(uint8_t on)
{
    HAL_GPIO_WritePin(MOTION_LED_PORT, MOTION_LED_PIN,
                      on ? MOTION_LED_ACTIVE : MOTION_LED_INACTIVE);
}

void RobotMotionLed_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(MOTION_LED_PORT, MOTION_LED_PIN, MOTION_LED_INACTIVE);
    gpio.Pin = MOTION_LED_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(MOTION_LED_PORT, &gpio);

    led_state = LED_STATE_IDLE;
    pulses_remaining = 0U;
    deadline_us = 0U;
    led_write(0U);
}

uint8_t RobotMotionLed_Schedule(uint8_t action, uint32_t now_us)
{
    uint8_t count;

    if (led_state != LED_STATE_IDLE)
        return 0U;

    if (action == ROBOT_MOTION_LED_SINGLE_PULSE)
        count = 1U;
    else if (action == ROBOT_MOTION_LED_DOUBLE_PULSE)
        count = 2U;
    else if (action == ROBOT_MOTION_LED_TRIPLE_PULSE_INTERNAL)
        count = 3U;
    else
        return 0U;

    pulses_remaining = count;
    led_state = LED_STATE_ON;
    deadline_us = now_us + MOTION_LED_PULSE_US;
    led_write(1U);
    return 1U;
}

void RobotMotionLed_Service(uint32_t now_us)
{
    if ((led_state == LED_STATE_IDLE) ||
        ((int32_t)(now_us - deadline_us) < 0))
        return;

    if (led_state == LED_STATE_ON)
    {
        led_write(0U);
        if (pulses_remaining > 0U)
            pulses_remaining--;
        if (pulses_remaining == 0U)
        {
            led_state = LED_STATE_IDLE;
        }
        else
        {
            led_state = LED_STATE_GAP;
            deadline_us = now_us + MOTION_LED_GAP_US;
        }
    }
    else
    {
        led_write(1U);
        led_state = LED_STATE_ON;
        deadline_us = now_us + MOTION_LED_PULSE_US;
    }
}
