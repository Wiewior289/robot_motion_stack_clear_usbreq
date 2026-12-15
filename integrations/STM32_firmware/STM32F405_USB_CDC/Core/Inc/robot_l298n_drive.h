#ifndef ROBOT_L298N_DRIVE_H
#define ROBOT_L298N_DRIVE_H

#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "robot_stm32_pwm_output.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ROBOT_L298N_OK = 0U,
    ROBOT_L298N_BAD_ARGUMENT,
    ROBOT_L298N_BAD_STATE,
    ROBOT_L298N_PWM_ERROR,
    ROBOT_L298N_DIRECTION_CHANGE_REQUIRED,
    ROBOT_L298N_DIRECTION_NOT_PREPARED
} RobotL298nStatus;

typedef enum {
    ROBOT_L298N_WHEEL_LEFT = 0U,
    ROBOT_L298N_WHEEL_RIGHT = 1U
} RobotL298nWheel;

typedef struct {
    TIM_HandleTypeDef *left_timer;
    uint32_t left_channel;
    TIM_HandleTypeDef *right_timer;
    uint32_t right_channel;
    uint8_t left_invert;
    uint8_t right_invert;
    uint8_t initialized;
    uint8_t started;
    int16_t left_command_permille;
    int16_t right_command_permille;
    int8_t left_prepared_direction;
    int8_t right_prepared_direction;
    RobotStm32PwmOutput left_pwm;
    RobotStm32PwmOutput right_pwm;
} RobotL298nDrive;

/* Bind configured timer channels and force all bridge inputs low.
 * Does not start PWM and does not energize either motor. */
RobotL298nStatus RobotL298nDrive_Init(RobotL298nDrive *drive,
                                      TIM_HandleTypeDef *left_timer,
                                      uint32_t left_channel,
                                      TIM_HandleTypeDef *right_timer,
                                      uint32_t right_channel,
                                      uint8_t left_invert,
                                      uint8_t right_invert);

/* Explicitly starts both PWM channels at zero duty. */
RobotL298nStatus RobotL298nDrive_StartZero(RobotL298nDrive *drive);

/*
 * Prepare bridge polarity without energizing the motor. PWM is forced to zero
 * before the direction pins are changed. The adapter must confirm this call,
 * record the direction epoch, and capture its encoder baseline before applying
 * a nonzero SetWheel command.
 */
RobotL298nStatus RobotL298nDrive_PrepareDirection(
    RobotL298nDrive *drive,
    RobotL298nWheel wheel,
    int8_t direction);

/*
 * Signed command: -1000 reverse, 0 coast, +1000 forward.
 * Nonzero values require a matching PrepareDirection token. SetWheel never
 * writes bridge direction GPIOs; command zero always coasts and clears token.
 */
RobotL298nStatus RobotL298nDrive_SetWheel(RobotL298nDrive *drive,
                                          RobotL298nWheel wheel,
                                          int16_t command_permille);

/* Both bridge inputs high: electrical brake state for L298N. */
RobotL298nStatus RobotL298nDrive_Brake(RobotL298nDrive *drive,
                                       RobotL298nWheel wheel);

/* PWM zero then bridge inputs low. Software stop, not a safety-rated E-stop. */
RobotL298nStatus RobotL298nDrive_Coast(RobotL298nDrive *drive,
                                       RobotL298nWheel wheel);

/* Coast both wheels. */
RobotL298nStatus RobotL298nDrive_Stop(RobotL298nDrive *drive);

#ifdef __cplusplus
}
#endif
#endif
