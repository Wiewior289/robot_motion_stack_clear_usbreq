#include "robot_adaptive_wheel_duty.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const RobotWheelSpeedEstimatorConfig k_config = {720U,191640U,100000U};

static RobotWheelSpeedEstimate fb(uint32_t count, uint32_t period, uint32_t age)
{
    RobotWheelSpeedEstimate v;
    memset(&v, 0, sizeof(v));
    v.status = ROBOT_WHEEL_SPEED_VALID;
    v.pulse_count = count;
    v.pulse_period_us = period;
    v.edge_age_us = age;
    return v;
}

static void test_independent_handoff_and_period_correction(void)
{
    RobotAdaptiveWheelDutyState left = {0}, right = {0};
    RobotWheelSpeedEstimate f = fb(2, 1330U, 0U);
    int16_t dl = 0, dr = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&left, 120, 650, 2U, 1000U, 1000U));
    assert(RobotAdaptiveWheelDuty_Begin(&right, 120, 500, 2U, 1000U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&left, &k_config, 120, &f, 2000U, 1000U, &dl));
    assert(dl == 650);
    f = fb(4, 1330U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&left, &k_config, 120, &f, 11000U, 1000U, &dl));
    assert(dl == 625); /* Correction once after window, not per scheduler tick. */
    f = fb(2, 2218U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&right, &k_config, 120, &f, 4000U, 1000U, &dr));
    assert(dr == 500);
}

static void test_overdue_edge_and_no_timestamp_reset(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    RobotWheelSpeedEstimate f = fb(2, 2218U, 0U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, 120, 500, 2U, 1000U, 1000U));
    f.edge_age_us = 2800U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 3800U, 1000U, &duty));
    assert(duty == 500);
    f.edge_age_us = 3000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 4000U, 1000U, &duty));
    assert(duty == 575);
    f.edge_age_us = 4000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 5000U, 1000U, &duty));
    assert(duty == 575);
    f.edge_age_us = 6000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 7000U, 1000U, &duty));
    assert(duty == 650);
    assert(f.edge_age_us == 6000U); /* Missing-edge timeout is external. */
}

static void test_normal_and_recovery_windows(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    RobotWheelSpeedEstimate f = fb(3, 2400U, 0U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, 120, 500, 2U, 0U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 10000U, 1000U, &duty));
    assert(duty == 525);
    f = fb(4, 2100U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 11000U, 1000U, &duty));
    assert(duty == 525);
    f.edge_age_us = 2500U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 13500U, 1000U, &duty));
    assert(duty == 525);
    f.edge_age_us = 3000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 14000U, 1000U, &duty));
    assert(duty == 600);
    f = fb(5, 2000U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 15000U, 1000U, &duty));
    assert(duty == 600);
    f = fb(9, 2000U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 24000U, 1000U, &duty));
    assert(duty == 575);
}

static void test_reverse_saturation_and_invalid_feedback(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    RobotWheelSpeedEstimate f = fb(5, 4000U, 10000U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, -120, -980, 5U, 0U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 10000U, 1000U, &duty));
    assert(duty == -1000);
    assert(!RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 20000U, 1000U, &duty));
    f.status = ROBOT_WHEEL_SPEED_STALE;
    assert(!RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 20000U, 1000U, &duty));
    RobotAdaptiveWheelDuty_Reset(&s);
    assert(!RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 20000U, 1000U, &duty));
}

static void test_wrap_and_direction_floor(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    RobotWheelSpeedEstimate f = fb(4, 1000U, 1U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, 120, 25, 3U, 0xFFFFFF00U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 0x00002610U, 1000U, &duty));
    assert(duty == 1);
}

static void test_new_edge_resets_age_without_double_counting_old_period(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    RobotWheelSpeedEstimate f = fb(2, 2218U, 3000U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, 120, 500, 2U, 1000U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 4000U, 1000U, &duty));
    assert(duty == 575);

    /* A real edge arrives before the next correction deadline. */
    f = fb(3, 3500U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 4500U, 1000U, &duty));
    assert(duty == 575);
    assert(s.last_pulse_count == 3U);

    /* Its old slow period cannot be counted again without another edge. */
    f.edge_age_us = 2500U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 7000U, 1000U, &duty));
    assert(duty == 575);

    /* Only the newly overdue edge age can justify another increase. */
    f.edge_age_us = 3500U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 8000U, 1000U, &duty));
    assert(duty == 650);
}

int main(void)
{
    test_independent_handoff_and_period_correction();
    test_overdue_edge_and_no_timestamp_reset();
    test_normal_and_recovery_windows();
    test_reverse_saturation_and_invalid_feedback();
    test_wrap_and_direction_floor();
    test_new_edge_resets_age_without_double_counting_old_period();
    puts("ADAPTIVE WHEEL DUTY tests: PASS");
    return 0;
}
