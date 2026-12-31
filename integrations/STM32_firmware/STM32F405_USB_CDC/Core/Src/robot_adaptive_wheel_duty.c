#include "robot_adaptive_wheel_duty.h"

#include <stddef.h>
#include <string.h>

static uint32_t abs_speed(int32_t value)
{
    return (uint32_t)((value < 0) ? -(int64_t)value : (int64_t)value);
}

void RobotAdaptiveWheelDuty_Reset(RobotAdaptiveWheelDutyState *state)
{
    if (state != NULL)
        (void)memset(state, 0, sizeof(*state));
}

uint8_t RobotAdaptiveWheelDuty_Begin(
    RobotAdaptiveWheelDutyState *state,
    int32_t target_mm_s, int16_t applied_duty_permille,
    uint32_t pulse_count, uint32_t now_us, uint16_t max_pwm_permille)
{
    uint16_t magnitude;
    int8_t direction;
    if ((state == NULL) || (target_mm_s == 0) ||
        (max_pwm_permille == 0U) || (max_pwm_permille > 1000U))
        return 0U;
    direction = (target_mm_s < 0) ? -1 : 1;
    if (((applied_duty_permille < 0) ? -1 : 1) != direction ||
        (applied_duty_permille == 0))
        return 0U;
    magnitude = (uint16_t)((applied_duty_permille < 0) ?
        -(int32_t)applied_duty_permille : (int32_t)applied_duty_permille);
    if (magnitude > max_pwm_permille)
        return 0U;

    state->duty_magnitude_permille = magnitude;
    state->last_pulse_count = pulse_count;
    state->last_correction_timestamp_us = now_us;
    state->direction = direction;
    state->active = 1U;
    return 1U;
}

uint8_t RobotAdaptiveWheelDuty_Step(
    RobotAdaptiveWheelDutyState *state,
    const RobotWheelSpeedEstimatorConfig *encoder_config,
    int32_t target_mm_s,
    const RobotWheelSpeedEstimate *feedback,
    uint32_t now_us,
    uint16_t max_pwm_permille,
    int16_t *out_signed_duty_permille)
{
    uint64_t numerator;
    uint64_t denominator;
    uint64_t expected_period_us;
    uint64_t upper_period_us;
    uint64_t lower_period_us;
    uint32_t correction_window_us;
    uint64_t recovery_period_us;
    uint16_t step_permille = ROBOT_ADAPTIVE_DUTY_STEP_PERMILLE;
    uint8_t new_edge;
    int8_t direction;
    int8_t correction = 0;
    uint16_t duty;

    if ((state == NULL) || (encoder_config == NULL) ||
        (feedback == NULL) || (out_signed_duty_permille == NULL) ||
        (state->active == 0U) || (target_mm_s == 0) ||
        (encoder_config->counts_per_revolution == 0U) ||
        (encoder_config->wheel_circumference_um == 0U) ||
        (feedback->status != ROBOT_WHEEL_SPEED_VALID) ||
        (max_pwm_permille == 0U) || (max_pwm_permille > 1000U))
        return 0U;

    direction = (target_mm_s < 0) ? -1 : 1;
    if ((state->direction != direction) ||
        (state->duty_magnitude_permille > max_pwm_permille))
        return 0U;

    /* um/count -> us/count at requested mm/s; 64-bit prevents overflow. */
    numerator = (uint64_t)encoder_config->wheel_circumference_um * 1000ULL;
    denominator = (uint64_t)encoder_config->counts_per_revolution *
                  (uint64_t)abs_speed(target_mm_s);
    expected_period_us = (numerator + denominator - 1ULL) / denominator;
    if (expected_period_us == 0ULL)
        expected_period_us = 1ULL;
    if (expected_period_us > 0x7FFFFFFFULL)
        return 0U;

    upper_period_us = (expected_period_us *
        (100ULL + ROBOT_ADAPTIVE_DUTY_PERIOD_TOLERANCE_PERCENT) + 99ULL) / 100ULL;
    lower_period_us = (expected_period_us *
        (100ULL - ROBOT_ADAPTIVE_DUTY_PERIOD_TOLERANCE_PERCENT)) / 100ULL;
    recovery_period_us = (expected_period_us *
        (100ULL + ROBOT_ADAPTIVE_DUTY_RECOVERY_TOLERANCE_PERCENT) + 99ULL) / 100ULL;
    if (recovery_period_us > 0xFFFFFFFFULL)
        return 0U;
    correction_window_us = (uint32_t)upper_period_us;
    if (correction_window_us < ROBOT_ADAPTIVE_DUTY_MIN_CORRECTION_WINDOW_US)
        correction_window_us = ROBOT_ADAPTIVE_DUTY_MIN_CORRECTION_WINDOW_US;

    new_edge = (feedback->pulse_count != state->last_pulse_count) ? 1U : 0U;
    if (new_edge != 0U)
    {
        state->last_pulse_count = feedback->pulse_count;
        /* A measured period is considered once, when a new edge arrives. */
        if (feedback->pulse_period_us < lower_period_us)
            correction = -1;
        else if (feedback->pulse_period_us > upper_period_us)
            correction = 1;
    }
    else if ((uint64_t)feedback->edge_age_us > recovery_period_us)
    {
        /* Missing edge: qualify at 1.2T, repeat no faster than 2T or 5 ms. */
        correction = 1;
        step_permille = ROBOT_ADAPTIVE_DUTY_RECOVERY_STEP_PERMILLE;
        correction_window_us = (uint32_t)(2ULL * expected_period_us);
        if (correction_window_us < ROBOT_ADAPTIVE_DUTY_RECOVERY_MIN_WINDOW_US)
            correction_window_us = ROBOT_ADAPTIVE_DUTY_RECOVERY_MIN_WINDOW_US;
    }

    if ((correction != 0) &&
        ((uint32_t)(now_us - state->last_correction_timestamp_us) >=
         correction_window_us))
    {
        duty = state->duty_magnitude_permille;
        if (correction > 0)
        {
            if ((uint32_t)duty + step_permille >= max_pwm_permille)
                duty = max_pwm_permille;
            else
                duty = (uint16_t)(duty + step_permille);
        }
        else
        {
            /* Preserve nonzero direction epoch for an active signed target. */
            if (duty <= step_permille)
                duty = 1U;
            else
                duty = (uint16_t)(duty - step_permille);
        }
        state->duty_magnitude_permille = duty;
        state->last_correction_timestamp_us = now_us;
    }

    *out_signed_duty_permille =
        (int16_t)(state->direction * (int32_t)state->duty_magnitude_permille);
    return 1U;
}
