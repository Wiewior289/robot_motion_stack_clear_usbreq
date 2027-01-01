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
    f.edge_age_us = 4999U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 5999U, 1000U, &duty));
    assert(duty == 500);
    f.edge_age_us = 5000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 6000U, 1000U, &duty));
    assert(duty == 550);
    f.edge_age_us = 9999U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 10999U, 1000U, &duty));
    assert(duty == 550);
    f.edge_age_us = 10000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 11000U, 1000U, &duty));
    assert(duty == 600);
    assert(f.edge_age_us == 10000U); /* Missing-edge timeout is external. */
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
    assert(duty == 525);
    f.edge_age_us = 4000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 15000U, 1000U, &duty));
    assert(duty == 575);
    f = fb(5, 2000U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 16000U, 1000U, &duty));
    assert(duty == 575);
    f = fb(9, 2000U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 25000U, 1000U, &duty));
    assert(duty == 550);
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
    RobotWheelSpeedEstimate f = fb(2, 2218U, 5000U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, 120, 500, 2U, 1000U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 6000U, 1000U, &duty));
    assert(duty == 550);

    /* A real edge arrives before the next correction deadline. */
    f = fb(3, 3500U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 6500U, 1000U, &duty));
    assert(duty == 550);
    assert(s.last_pulse_count == 3U);

    /* Its old slow period cannot be counted again without another edge. */
    f.edge_age_us = 2500U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 9000U, 1000U, &duty));
    assert(duty == 550);

    /* Only the newly overdue edge age can justify another increase. */
    f.edge_age_us = 3500U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 120, &f, 11000U, 1000U, &duty));
    assert(duty == 600);
}

static void test_low_speed_recovery_two_periods(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    RobotWheelSpeedEstimate f = fb(2, 5324U, 6389U);
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_Begin(&s, 50, 400, 2U, 0U, 1000U));
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 50, &f, 6389U, 1000U, &duty));
    assert(duty == 400);
    f.edge_age_us = 10647U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 50, &f, 10647U, 1000U, &duty));
    assert(duty == 400);
    f.edge_age_us = 10648U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, 50, &f, 10648U, 1000U, &duty));
    assert(duty == 450);
    assert(s.last_correction_timestamp_us == 10648U);
    f.status = ROBOT_WHEEL_SPEED_STALE;
    assert(!RobotAdaptiveWheelDuty_Step(&s, &k_config, 50, &f, 100001U, 1000U, &duty));
}

static void test_two_percent_boundary_and_counters(void)
{
    RobotAdaptiveWheelDutyState s = {0};
    int16_t duty = 0;
    assert(RobotAdaptiveWheelDuty_ExpectedPeriodUs(&k_config, -120) == 2219U);
    assert(RobotAdaptiveWheelDuty_ExpectedPeriodUs(&k_config, 0) == 0U);
    assert(RobotAdaptiveWheelDuty_Begin(&s, -120, -500, 2U, 0U, 1000U));
    RobotWheelSpeedEstimate f = fb(3, 2174U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 10000U, 1000U, &duty));
    assert(duty == -500);
    f = fb(4, 2173U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 20000U, 1000U, &duty));
    assert(duty == -475 && s.normal_down_count == 1U &&
           s.last_correction_kind == 2U && s.last_correction_delta_permille == -25);
    f = fb(5, 2264U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 30000U, 1000U, &duty));
    assert(duty == -475);
    f = fb(6, 2265U, 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 40000U, 1000U, &duty));
    assert(duty == -500 && s.normal_up_count == 1U &&
           s.last_correction_kind == 1U && s.last_correction_delta_permille == 25);
    f.edge_age_us = 5000U;
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 45000U, 1000U, &duty));
    assert(duty == -550 && s.recovery_count == 1U &&
           s.last_correction_kind == 3U && s.last_correction_delta_permille == 50);
    assert(RobotAdaptiveWheelDuty_Begin(&s, -120, -1000, 6U, 45000U, 1000U));
    assert(s.normal_up_count == 0U && s.normal_down_count == 0U && s.recovery_count == 0U);
    assert(RobotAdaptiveWheelDuty_Step(&s, &k_config, -120, &f, 50000U, 1000U, &duty));
    assert(duty == -1000 && s.last_correction_kind == 3U &&
           s.last_correction_delta_permille == 0 && s.recovery_count == 0U);
}

int main(void)
{
    test_two_percent_boundary_and_counters();
    test_low_speed_recovery_two_periods();
    test_independent_handoff_and_period_correction();
    test_overdue_edge_and_no_timestamp_reset();
    test_normal_and_recovery_windows();
    test_reverse_saturation_and_invalid_feedback();
    test_wrap_and_direction_floor();
    test_new_edge_resets_age_without_double_counting_old_period();
    puts("ADAPTIVE WHEEL DUTY tests: PASS");
    return 0;
}
