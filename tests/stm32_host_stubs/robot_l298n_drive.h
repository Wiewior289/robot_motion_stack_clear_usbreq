#ifndef ROBOT_L298N_DRIVE_H
#define ROBOT_L298N_DRIVE_H
#include <stdint.h>
typedef enum {
    ROBOT_L298N_OK = 0U,
    ROBOT_L298N_BAD_ARGUMENT,
    ROBOT_L298N_BAD_STATE,
    ROBOT_L298N_PWM_ERROR,
    ROBOT_L298N_DIRECTION_CHANGE_REQUIRED
} RobotL298nStatus;
typedef enum {
    ROBOT_L298N_WHEEL_LEFT = 0U,
    ROBOT_L298N_WHEEL_RIGHT = 1U
} RobotL298nWheel;
typedef struct {
    uint8_t initialized;
    uint8_t started;
    int16_t command[2];
} RobotL298nDrive;
RobotL298nStatus RobotL298nDrive_StartZero(RobotL298nDrive *drive);
RobotL298nStatus RobotL298nDrive_SetWheel(RobotL298nDrive *drive, RobotL298nWheel wheel, int16_t command_permille);
RobotL298nStatus RobotL298nDrive_Coast(RobotL298nDrive *drive, RobotL298nWheel wheel);
RobotL298nStatus RobotL298nDrive_Stop(RobotL298nDrive *drive);
#endif
