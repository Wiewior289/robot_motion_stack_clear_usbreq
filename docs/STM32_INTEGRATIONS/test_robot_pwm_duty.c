#include "robot_pwm_duty.h"

#include <assert.h>
#include <stdio.h>

static void expect(uint32_t arr, uint16_t duty, uint32_t expected)
{
    uint32_t actual = 0xFFFFFFFFUL;
    assert(RobotPwmDuty_ComputeCompare(arr, duty, &actual) == 1U);
    assert(actual == expected);
}

int main(void)
{
    uint32_t compare = 0U;

    expect(999U, 0U, 0U);
    expect(999U, 1U, 1U);
    expect(999U, 250U, 250U);
    expect(999U, 500U, 500U);
    expect(999U, 999U, 999U);
    expect(999U, 1000U, 1000U);
    expect(65534U, 1000U, 65535U);

    assert(RobotPwmDuty_ComputeCompare(999U, 1001U, &compare) == 0U);
    assert(RobotPwmDuty_ComputeCompare(65535U, 1000U, &compare) == 0U);
    assert(RobotPwmDuty_ComputeCompare(999U, 500U, 0) == 0U);

    puts("STM32 PWM duty math tests: PASS");
    return 0;
}
