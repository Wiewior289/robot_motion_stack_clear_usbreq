#include "robot_pwm_duty.h"

uint8_t RobotPwmDuty_ComputeCompare(uint32_t autoreload,
                                    uint16_t duty_permille,
                                    uint32_t *out_compare)
{
    uint64_t period_counts;
    uint64_t compare;

    if ((out_compare == 0) ||
        (autoreload > ROBOT_PWM_DUTY_MAX_AUTORELOAD) ||
        (duty_permille > ROBOT_PWM_DUTY_PERMILLE_MAX))
    {
        return 0U;
    }

    period_counts = (uint64_t)autoreload + 1ULL;
    compare = ((period_counts * (uint64_t)duty_permille) + 500ULL) / 1000ULL;
    if (compare > period_counts)
    {
        return 0U;
    }

    *out_compare = (uint32_t)compare;
    return 1U;
}
