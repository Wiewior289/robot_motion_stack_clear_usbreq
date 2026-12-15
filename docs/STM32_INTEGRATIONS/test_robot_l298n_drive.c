#include "robot_l298n_drive.h"
#include "main.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

GPIO_TypeDef g_gpio_b;
static TIM_TypeDef g_left_timer_instance;
static TIM_TypeDef g_right_timer_instance;
static TIM_HandleTypeDef g_left_timer = { &g_left_timer_instance };
static TIM_HandleTypeDef g_right_timer = { &g_right_timer_instance };
static uint16_t g_left_duty;
static uint16_t g_right_duty;
static uint8_t g_fail_pwm_write;

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    if (state == GPIO_PIN_SET)
        port->ODR |= pin;
    else
        port->ODR &= ~(uint32_t)pin;
}

static uint16_t *duty_for(const RobotStm32PwmOutput *output)
{
    return (output->timer == &g_left_timer) ? &g_left_duty : &g_right_duty;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_Init(
    RobotStm32PwmOutput *output,
    TIM_HandleTypeDef *timer,
    uint32_t channel)
{
    if ((output == NULL) || (timer == NULL))
        return ROBOT_STM32_PWM_OUTPUT_BAD_ARGUMENT;
    memset(output, 0, sizeof(*output));
    output->timer = timer;
    output->channel = channel;
    output->configured = 1U;
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_StartZero(
    RobotStm32PwmOutput *output)
{
    if ((output == NULL) || (output->configured == 0U))
        return ROBOT_STM32_PWM_OUTPUT_BAD_STATE;
    *duty_for(output) = 0U;
    output->running = 1U;
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_SetDutyPermille(
    RobotStm32PwmOutput *output,
    uint16_t duty_permille)
{
    if ((output == NULL) || (output->running == 0U) ||
        (duty_permille > 1000U))
        return ROBOT_STM32_PWM_OUTPUT_BAD_STATE;
    if (g_fail_pwm_write != 0U)
        return ROBOT_STM32_PWM_OUTPUT_HAL_ERROR;
    *duty_for(output) = duty_permille;
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

RobotStm32PwmOutputStatus RobotStm32PwmOutput_Stop(
    RobotStm32PwmOutput *output)
{
    if (output == NULL)
        return ROBOT_STM32_PWM_OUTPUT_BAD_ARGUMENT;
    *duty_for(output) = 0U;
    output->running = 0U;
    return ROBOT_STM32_PWM_OUTPUT_OK;
}

uint8_t RobotStm32PwmOutput_IsRunning(
    const RobotStm32PwmOutput *output)
{
    return ((output != NULL) && (output->running != 0U)) ? 1U : 0U;
}

static void reset_fixture(void)
{
    memset(&g_gpio_b, 0, sizeof(g_gpio_b));
    memset(&g_left_timer_instance, 0, sizeof(g_left_timer_instance));
    memset(&g_right_timer_instance, 0, sizeof(g_right_timer_instance));
    g_left_duty = 0U;
    g_right_duty = 0U;
    g_fail_pwm_write = 0U;
}

static void test_direction_token_and_same_direction_updates(void)
{
    RobotL298nDrive drive = {0};
    uint32_t direction_mask = TRACTION_IN1_Pin | TRACTION_IN2_Pin;

    reset_fixture();
    assert(RobotL298nDrive_Init(
        &drive, &g_left_timer, TIM_CHANNEL_1,
        &g_right_timer, TIM_CHANNEL_1, 0U, 0U) == ROBOT_L298N_OK);
    assert((GPIOB->ODR & direction_mask) == 0U);
    assert(RobotL298nDrive_StartZero(&drive) == ROBOT_L298N_OK);

    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, 100) ==
        ROBOT_L298N_DIRECTION_NOT_PREPARED);
    assert(g_left_duty == 0U);

    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, 1) == ROBOT_L298N_OK);
    assert(drive.left_prepared_direction == 1);
    assert((GPIOB->ODR & direction_mask) == TRACTION_IN1_Pin);
    assert(g_left_duty == 0U);

    /* Prepare is safe to repeat while still at zero duty. */
    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, 1) == ROBOT_L298N_OK);

    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, 100) == ROBOT_L298N_OK);
    assert(g_left_duty == 100U);
    assert((GPIOB->ODR & direction_mask) == TRACTION_IN1_Pin);

    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, 250) == ROBOT_L298N_OK);
    assert(g_left_duty == 250U);
    assert((GPIOB->ODR & direction_mask) == TRACTION_IN1_Pin);

    /* An explicit prepare during nonzero drive cannot change polarity. */
    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, -1) ==
        ROBOT_L298N_DIRECTION_CHANGE_REQUIRED);

    assert(RobotL298nDrive_Coast(
        &drive, ROBOT_L298N_WHEEL_LEFT) == ROBOT_L298N_OK);
    assert(drive.left_prepared_direction == 0);
    assert(g_left_duty == 0U);
    assert((GPIOB->ODR & direction_mask) == 0U);

    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, -100) ==
        ROBOT_L298N_DIRECTION_NOT_PREPARED);
    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, -1) == ROBOT_L298N_OK);
    assert((GPIOB->ODR & direction_mask) == TRACTION_IN2_Pin);
    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, -100) == ROBOT_L298N_OK);
    assert(g_left_duty == 100U);

    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, 100) ==
        ROBOT_L298N_DIRECTION_CHANGE_REQUIRED);
    assert(g_left_duty == 0U);
    assert(drive.left_prepared_direction == 0);
    assert((GPIOB->ODR & direction_mask) == 0U);
}

static void test_pwm_failure_coasts_and_clears_preparation(void)
{
    RobotL298nDrive drive = {0};
    uint32_t direction_mask = TRACTION_IN1_Pin | TRACTION_IN2_Pin;

    reset_fixture();
    assert(RobotL298nDrive_Init(
        &drive, &g_left_timer, TIM_CHANNEL_1,
        &g_right_timer, TIM_CHANNEL_1, 0U, 0U) == ROBOT_L298N_OK);
    assert(RobotL298nDrive_StartZero(&drive) == ROBOT_L298N_OK);
    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, 1) == ROBOT_L298N_OK);

    g_fail_pwm_write = 1U;
    assert(RobotL298nDrive_SetWheel(
        &drive, ROBOT_L298N_WHEEL_LEFT, 100) == ROBOT_L298N_PWM_ERROR);
    assert(drive.left_command_permille == 0);
    assert(drive.left_prepared_direction == 0);
    assert((GPIOB->ODR & direction_mask) == 0U);
}

static void test_brake_and_stop_clear_preparation(void)
{
    RobotL298nDrive drive = {0};

    reset_fixture();
    assert(RobotL298nDrive_Init(
        &drive, &g_left_timer, TIM_CHANNEL_1,
        &g_right_timer, TIM_CHANNEL_1, 0U, 0U) == ROBOT_L298N_OK);
    assert(RobotL298nDrive_StartZero(&drive) == ROBOT_L298N_OK);

    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, 1) == ROBOT_L298N_OK);
    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_RIGHT, -1) == ROBOT_L298N_OK);
    assert(RobotL298nDrive_Brake(
        &drive, ROBOT_L298N_WHEEL_LEFT) == ROBOT_L298N_OK);
    assert(drive.left_prepared_direction == 0);

    assert(RobotL298nDrive_PrepareDirection(
        &drive, ROBOT_L298N_WHEEL_LEFT, 1) == ROBOT_L298N_OK);
    assert(RobotL298nDrive_Stop(&drive) == ROBOT_L298N_OK);
    assert(drive.left_prepared_direction == 0);
    assert(drive.right_prepared_direction == 0);
    assert(g_left_duty == 0U && g_right_duty == 0U);
}

int main(void)
{
    test_direction_token_and_same_direction_updates();
    test_pwm_failure_coasts_and_clears_preparation();
    test_brake_and_stop_clear_preparation();
    puts("ROBOT L298N DRIVER tests: PASS");
    return 0;
}
