#ifndef ROBOT_PWM_DUTY_H
#define ROBOT_PWM_DUTY_H

#include <stdint.h>

#define ROBOT_PWM_DUTY_PERMILLE_MAX 1000U
#define ROBOT_PWM_DUTY_MAX_AUTORELOAD 65534UL

/*
 * Convert a 0..1000 permille duty request to a timer compare value.
 * The supported range keeps ARR + 1 representable by a 16-bit F4 PWM CCR.
 * Returns 1 on success and 0 for invalid arguments/ranges.
 */
uint8_t RobotPwmDuty_ComputeCompare(uint32_t autoreload,
                                    uint16_t duty_permille,
                                    uint32_t *out_compare);

#endif
