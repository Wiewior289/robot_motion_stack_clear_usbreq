#include "robot_l298n_drive.h"
#include "main.h"

#include <string.h>

static void write_wheel_direction(RobotL298nWheel wheel,
                                  GPIO_PinState in_a,
                                  GPIO_PinState in_b)
{
    if (wheel == ROBOT_L298N_WHEEL_LEFT) {
        HAL_GPIO_WritePin(TRACTION_IN1_GPIO_Port, TRACTION_IN1_Pin, in_a);
        HAL_GPIO_WritePin(TRACTION_IN2_GPIO_Port, TRACTION_IN2_Pin, in_b);
    } else {
        HAL_GPIO_WritePin(TRACTION_IN3_GPIO_Port, TRACTION_IN3_Pin, in_a);
        HAL_GPIO_WritePin(TRACTION_IN4_GPIO_Port, TRACTION_IN4_Pin, in_b);
    }
}

static RobotStm32PwmOutput *wheel_pwm(RobotL298nDrive *drive,
                                      RobotL298nWheel wheel)
{
    return (wheel == ROBOT_L298N_WHEEL_LEFT) ?
           &drive->left_pwm : &drive->right_pwm;
}

static int16_t *wheel_command(RobotL298nDrive *drive,
                              RobotL298nWheel wheel)
{
    return (wheel == ROBOT_L298N_WHEEL_LEFT) ?
           &drive->left_command_permille : &drive->right_command_permille;
}

static uint8_t wheel_invert(const RobotL298nDrive *drive,
                            RobotL298nWheel wheel)
{
    return (wheel == ROBOT_L298N_WHEEL_LEFT) ?
           drive->left_invert : drive->right_invert;
}

static uint8_t valid_wheel(RobotL298nWheel wheel)
{
    return (wheel == ROBOT_L298N_WHEEL_LEFT ||
            wheel == ROBOT_L298N_WHEEL_RIGHT) ? 1U : 0U;
}

RobotL298nStatus RobotL298nDrive_Init(RobotL298nDrive *drive,
                                      TIM_HandleTypeDef *left_timer,
                                      uint32_t left_channel,
                                      TIM_HandleTypeDef *right_timer,
                                      uint32_t right_channel,
                                      uint8_t left_invert,
                                      uint8_t right_invert)
{
    if ((drive == NULL) || (left_timer == NULL) || (right_timer == NULL) ||
        (left_timer == right_timer) ||
        (left_invert > 1U) || (right_invert > 1U))
        return ROBOT_L298N_BAD_ARGUMENT;

    (void)memset(drive, 0, sizeof(*drive));
    HAL_GPIO_WritePin(GPIOB,
                      TRACTION_IN1_Pin | TRACTION_IN2_Pin |
                      TRACTION_IN3_Pin | TRACTION_IN4_Pin,
                      GPIO_PIN_RESET);

    if (RobotStm32PwmOutput_Init(&drive->left_pwm,
                                 left_timer, left_channel) !=
        ROBOT_STM32_PWM_OUTPUT_OK)
        return ROBOT_L298N_PWM_ERROR;

    if (RobotStm32PwmOutput_Init(&drive->right_pwm,
                                 right_timer, right_channel) !=
        ROBOT_STM32_PWM_OUTPUT_OK)
        return ROBOT_L298N_PWM_ERROR;

    drive->left_timer = left_timer;
    drive->left_channel = left_channel;
    drive->right_timer = right_timer;
    drive->right_channel = right_channel;
    drive->left_invert = left_invert;
    drive->right_invert = right_invert;
    drive->initialized = 1U;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_StartZero(RobotL298nDrive *drive)
{
    if ((drive == NULL) || (drive->initialized == 0U))
        return ROBOT_L298N_BAD_STATE;
    if (drive->started != 0U)
        return ROBOT_L298N_OK;

    if (RobotStm32PwmOutput_StartZero(&drive->left_pwm) !=
        ROBOT_STM32_PWM_OUTPUT_OK)
        return ROBOT_L298N_PWM_ERROR;
    if (RobotStm32PwmOutput_StartZero(&drive->right_pwm) !=
        ROBOT_STM32_PWM_OUTPUT_OK) {
        (void)RobotStm32PwmOutput_Stop(&drive->left_pwm);
        return ROBOT_L298N_PWM_ERROR;
    }
    drive->started = 1U;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_PrepareDirection(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel,
    int8_t direction)
{
    RobotStm32PwmOutput *pwm;
    int16_t *previous;
    uint8_t reverse;

    if ((drive == NULL) || (drive->initialized == 0U) ||
        (drive->started == 0U) || (valid_wheel(wheel) == 0U) ||
        ((direction != -1) && (direction != 1)))
        return ROBOT_L298N_BAD_ARGUMENT;

    pwm = wheel_pwm(drive, wheel);
    previous = wheel_command(drive, wheel);

    /* Direction changes are only legal from a de-energized channel. */
    if (*previous != 0)
        return ROBOT_L298N_DIRECTION_CHANGE_REQUIRED;

    if (RobotStm32PwmOutput_SetDutyPermille(pwm, 0U) !=
        ROBOT_STM32_PWM_OUTPUT_OK)
        return ROBOT_L298N_PWM_ERROR;

    reverse = (direction < 0) ? 1U : 0U;
    if (wheel_invert(drive, wheel) != 0U)
        reverse = (uint8_t)!reverse;

    if (reverse != 0U)
        write_wheel_direction(wheel, GPIO_PIN_RESET, GPIO_PIN_SET);
    else
        write_wheel_direction(wheel, GPIO_PIN_SET, GPIO_PIN_RESET);

    *previous = 0;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_SetWheel(RobotL298nDrive *drive,
                                          RobotL298nWheel wheel,
                                          int16_t command_permille)
{
    RobotStm32PwmOutput *pwm;
    int16_t *previous;
    int32_t magnitude;
    uint8_t reverse;

    if ((drive == NULL) || (drive->initialized == 0U) ||
        (drive->started == 0U) || (valid_wheel(wheel) == 0U) ||
        (command_permille < -1000) || (command_permille > 1000))
        return ROBOT_L298N_BAD_ARGUMENT;

    pwm = wheel_pwm(drive, wheel);
    previous = wheel_command(drive, wheel);

    if (command_permille == 0)
    {
        if (RobotStm32PwmOutput_SetDutyPermille(pwm, 0U) !=
            ROBOT_STM32_PWM_OUTPUT_OK)
            return ROBOT_L298N_PWM_ERROR;
        write_wheel_direction(wheel, GPIO_PIN_RESET, GPIO_PIN_RESET);
        *previous = 0;
        return ROBOT_L298N_OK;
    }

    reverse = (command_permille < 0) ? 1U : 0U;
    if (wheel_invert(drive, wheel) != 0U)
        reverse = (uint8_t)!reverse;

    /*
     * A direct nonzero sign change is forbidden. The platform adapter must
     * request coast, wait for its commissioned zero-speed/deadtime condition,
     * and then submit the new direction as a separate call.
     */
    if (*previous != 0)
    {
        uint8_t previous_reverse = (*previous < 0) ? 1U : 0U;
        if (wheel_invert(drive, wheel) != 0U)
            previous_reverse = (uint8_t)!previous_reverse;

        if (previous_reverse != reverse)
        {
            if (RobotStm32PwmOutput_SetDutyPermille(pwm, 0U) !=
                ROBOT_STM32_PWM_OUTPUT_OK)
                return ROBOT_L298N_PWM_ERROR;
            write_wheel_direction(wheel, GPIO_PIN_RESET, GPIO_PIN_RESET);
            *previous = 0;
            return ROBOT_L298N_DIRECTION_CHANGE_REQUIRED;
        }
    }

    magnitude = (command_permille < 0) ?
                -(int32_t)command_permille : (int32_t)command_permille;

    if (*previous == 0)
    {
        if (reverse != 0U)
            write_wheel_direction(wheel, GPIO_PIN_RESET, GPIO_PIN_SET);
        else
            write_wheel_direction(wheel, GPIO_PIN_SET, GPIO_PIN_RESET);
    }

    if (RobotStm32PwmOutput_SetDutyPermille(
            pwm, (uint16_t)magnitude) != ROBOT_STM32_PWM_OUTPUT_OK) {
        (void)RobotStm32PwmOutput_SetDutyPermille(pwm, 0U);
        write_wheel_direction(wheel, GPIO_PIN_RESET, GPIO_PIN_RESET);
        *previous = 0;
        return ROBOT_L298N_PWM_ERROR;
    }

    *previous = command_permille;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_Brake(RobotL298nDrive *drive,
                                       RobotL298nWheel wheel)
{
    if ((drive == NULL) || (drive->initialized == 0U) ||
        (drive->started == 0U) || (valid_wheel(wheel) == 0U))
        return ROBOT_L298N_BAD_STATE;

    if (RobotStm32PwmOutput_SetDutyPermille(wheel_pwm(drive, wheel), 0U) !=
        ROBOT_STM32_PWM_OUTPUT_OK)
        return ROBOT_L298N_PWM_ERROR;
    write_wheel_direction(wheel, GPIO_PIN_SET, GPIO_PIN_SET);
    *wheel_command(drive, wheel) = 0;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_Coast(RobotL298nDrive *drive,
                                       RobotL298nWheel wheel)
{
    if ((drive == NULL) || (drive->initialized == 0U) ||
        (drive->started == 0U) || (valid_wheel(wheel) == 0U))
        return ROBOT_L298N_BAD_STATE;

    if (RobotStm32PwmOutput_SetDutyPermille(wheel_pwm(drive, wheel), 0U) !=
        ROBOT_STM32_PWM_OUTPUT_OK)
        return ROBOT_L298N_PWM_ERROR;
    write_wheel_direction(wheel, GPIO_PIN_RESET, GPIO_PIN_RESET);
    *wheel_command(drive, wheel) = 0;
    return ROBOT_L298N_OK;
}

RobotL298nStatus RobotL298nDrive_Stop(RobotL298nDrive *drive)
{
    RobotL298nStatus left;
    RobotL298nStatus right;
    if ((drive == NULL) || (drive->initialized == 0U) ||
        (drive->started == 0U))
        return ROBOT_L298N_BAD_STATE;

    left = RobotL298nDrive_Coast(drive, ROBOT_L298N_WHEEL_LEFT);
    right = RobotL298nDrive_Coast(drive, ROBOT_L298N_WHEEL_RIGHT);
    return (left == ROBOT_L298N_OK && right == ROBOT_L298N_OK) ?
           ROBOT_L298N_OK : ROBOT_L298N_PWM_ERROR;
}
