#include "robot_differential_drive.h"

#include <limits.h>
#include <stddef.h>

static int64_t abs_i64(int64_t value)
{
    return (value < 0) ? -value : value;
}

static int32_t clamp_i32(int64_t value, int32_t limit)
{
    if (value > (int64_t)limit)
        return limit;
    if (value < -(int64_t)limit)
        return -limit;
    return (int32_t)value;
}

uint8_t RobotDifferentialDrive_ComputeWheelTargets(
    const RobotDifferentialDriveConfig *config,
    int32_t linear_velocity_mm_s,
    int32_t angular_velocity_mrad_s,
    int32_t *out_left_mm_s,
    int32_t *out_right_mm_s)
{
    int64_t turn_delta_mm_s;
    int64_t left;
    int64_t right;
    int64_t peak;
    int64_t scale_limit;

    if ((config == 0) || (out_left_mm_s == 0) ||
        (out_right_mm_s == 0) ||
        (config->track_width_mm == 0U) ||
        (config->max_wheel_speed_mm_s <= 0))
        return 0U;

    /*
     * omega is mrad/s. omega * track_width / 2000 gives
     * the +/- half-track tangential speed in mm/s.
     */
    turn_delta_mm_s =
        ((int64_t)angular_velocity_mrad_s *
         (int64_t)config->track_width_mm) / 2000LL;

    left = (int64_t)linear_velocity_mm_s - turn_delta_mm_s;
    right = (int64_t)linear_velocity_mm_s + turn_delta_mm_s;

    peak = abs_i64(left);
    if (abs_i64(right) > peak)
        peak = abs_i64(right);

    scale_limit = (int64_t)config->max_wheel_speed_mm_s;
    if (peak > scale_limit)
    {
        /* Preserve curvature by scaling both wheel targets together. */
        left = (left * scale_limit) / peak;
        right = (right * scale_limit) / peak;
    }

    *out_left_mm_s = clamp_i32(left, config->max_wheel_speed_mm_s);
    *out_right_mm_s = clamp_i32(right, config->max_wheel_speed_mm_s);
    return 1U;
}

static uint8_t validate_pi_inputs(
    const RobotDifferentialDriveConfig *config,
    const RobotDifferentialDriveWheelState *state)
{
    return ((config != NULL) && (state != NULL) &&
            (config->max_wheel_speed_mm_s > 0) &&
            (config->max_pwm_permille > 0U) &&
            (config->max_pwm_permille <= ROBOT_DIFF_DRIVE_DUTY_MAX_PERMILLE) &&
            (config->integral_limit_permille >= 0)) ? 1U : 0U;
}

static int64_t target_magnitude(int32_t value)
{
    return (value < 0) ? -(int64_t)value : (int64_t)value;
}

static int64_t clamp_measured_speed(
    int32_t measured_speed_mm_s,
    int32_t max_speed_mm_s)
{
    if (measured_speed_mm_s > max_speed_mm_s)
        return max_speed_mm_s;
    if (measured_speed_mm_s < -max_speed_mm_s)
        return -(int64_t)max_speed_mm_s;
    return measured_speed_mm_s;
}

static int64_t feedforward_permille(
    const RobotDifferentialDriveConfig *config,
    int64_t target_abs_mm_s)
{
    int64_t numerator = target_abs_mm_s *
                        (int64_t)config->max_pwm_permille;
    int64_t denominator = (int64_t)config->max_wheel_speed_mm_s;
    int64_t value = (numerator + (denominator / 2LL)) / denominator;

    if (value > (int64_t)config->max_pwm_permille)
        value = config->max_pwm_permille;
    return value;
}

static int64_t projected_speed_error(
    int32_t target_speed_mm_s,
    int32_t measured_speed_mm_s,
    int32_t max_speed_mm_s)
{
    int64_t measured = clamp_measured_speed(
        measured_speed_mm_s, max_speed_mm_s);
    int64_t projected = (target_speed_mm_s < 0) ? -measured : measured;

    return target_magnitude(target_speed_mm_s) - projected;
}

static int64_t proportional_correction(
    const RobotDifferentialDriveConfig *config,
    int64_t error)
{
    return (error * (int64_t)config->kp_q8) / 256LL;
}

static int64_t compute_integral_delta(
    int64_t error,
    uint16_t ki_q8,
    uint32_t elapsed_us)
{
    const int64_t scale = 256000000LL;
    int64_t weighted_error = error * (int64_t)ki_q8;
    int64_t whole = weighted_error / scale;
    int64_t remainder = weighted_error % scale;

    /*
     * Keep the exact truncation semantics of (error * ki * dt) / scale
     * without forming the potentially overflowing three-factor product.
     * With the public types and dt <= INT32_MAX, both terms fit int64_t.
     */
    return (whole * (int64_t)elapsed_us) +
           ((remainder * (int64_t)elapsed_us) / scale);
}

static int64_t clamp_integral(int64_t integral, int64_t limit)
{
    if (integral > limit)
        return limit;
    if (integral < -limit)
        return -limit;
    return integral;
}

void RobotDifferentialDrive_ResetWheel(
    RobotDifferentialDriveWheelState *state)
{
    if (state != NULL)
        state->integral_permille = 0;
}

uint8_t RobotDifferentialDrive_TrackWheelPI(
    const RobotDifferentialDriveConfig *config,
    RobotDifferentialDriveWheelState *state,
    int32_t target_speed_mm_s,
    int32_t measured_speed_mm_s,
    int16_t tracked_duty_permille)
{
    int64_t error;
    int64_t ff;
    int64_t p;
    int64_t tracked_magnitude;
    int64_t required_integral;
    int64_t integral_limit;

    if ((validate_pi_inputs(config, state) == 0U) ||
        (tracked_duty_permille > (int16_t)config->max_pwm_permille) ||
        (tracked_duty_permille < -(int16_t)config->max_pwm_permille))
        return 0U;

    if (target_speed_mm_s == 0)
    {
        if (tracked_duty_permille != 0)
            return 0U;
        state->integral_permille = 0;
        return 1U;
    }

    if (((target_speed_mm_s > 0) && (tracked_duty_permille < 0)) ||
        ((target_speed_mm_s < 0) && (tracked_duty_permille > 0)))
        return 0U;

    target_speed_mm_s = clamp_i32(
        target_speed_mm_s, config->max_wheel_speed_mm_s);
    error = projected_speed_error(
        target_speed_mm_s, measured_speed_mm_s,
        config->max_wheel_speed_mm_s);
    ff = feedforward_permille(
        config, target_magnitude(target_speed_mm_s));
    p = proportional_correction(config, error);
    tracked_magnitude = target_magnitude(tracked_duty_permille);
    required_integral = tracked_magnitude - ff - p;
    integral_limit = config->integral_limit_permille;

    if ((required_integral > integral_limit) ||
        (required_integral < -integral_limit))
        return 0U;

    state->integral_permille = (int32_t)required_integral;
    return 1U;
}

uint8_t RobotDifferentialDrive_UpdateWheelPI(
    const RobotDifferentialDriveConfig *config,
    RobotDifferentialDriveWheelState *state,
    int32_t target_speed_mm_s,
    int32_t measured_speed_mm_s,
    uint32_t elapsed_us,
    int16_t *out_duty_permille)
{
    int64_t error;
    int64_t ff;
    int64_t proportional;
    int64_t integral_delta;
    int64_t candidate_integral;
    int64_t raw_magnitude;
    int64_t max_output;
    int64_t integral_limit;
    int64_t magnitude;
    int8_t output_sign;
    uint8_t integrate;

    if ((out_duty_permille == NULL) ||
        (validate_pi_inputs(config, state) == 0U) ||
        (elapsed_us == 0U) ||
        (config->max_update_interval_us == 0U) ||
        (config->max_update_interval_us > (uint32_t)INT32_MAX) ||
        (elapsed_us > config->max_update_interval_us))
    {
        if (out_duty_permille != NULL)
            *out_duty_permille = 0;
        return 0U;
    }

    if (target_speed_mm_s == 0)
    {
        state->integral_permille = 0;
        *out_duty_permille = 0;
        return 1U;
    }

    target_speed_mm_s = clamp_i32(
        target_speed_mm_s, config->max_wheel_speed_mm_s);
    measured_speed_mm_s = clamp_i32(
        measured_speed_mm_s, config->max_wheel_speed_mm_s);
    output_sign = (target_speed_mm_s < 0) ? -1 : 1;

    error = projected_speed_error(
        target_speed_mm_s, measured_speed_mm_s,
        config->max_wheel_speed_mm_s);
    ff = feedforward_permille(
        config, target_magnitude(target_speed_mm_s));
    proportional = proportional_correction(config, error);
    integral_delta = compute_integral_delta(
        error, config->ki_q8, elapsed_us);

    integral_limit = config->integral_limit_permille;
    candidate_integral = clamp_integral(
        (int64_t)state->integral_permille + integral_delta,
        integral_limit);
    raw_magnitude = ff + proportional + candidate_integral;
    max_output = (int64_t)config->max_pwm_permille;

    /* Conditional anti-windup at both magnitude limits: zero and max duty. */
    integrate = 1U;
    if ((raw_magnitude > max_output) && (error > 0))
        integrate = 0U;
    else if ((raw_magnitude < 0LL) && (error < 0))
        integrate = 0U;

    if (integrate != 0U)
    {
        state->integral_permille = (int32_t)candidate_integral;
        raw_magnitude = ff + proportional + candidate_integral;
    }
    else
    {
        raw_magnitude = ff + proportional +
                        (int64_t)state->integral_permille;
    }

    if (raw_magnitude < 0LL)
        magnitude = 0LL;
    else if (raw_magnitude > max_output)
        magnitude = max_output;
    else
        magnitude = raw_magnitude;

    /*
     * Preserve a nonzero signed H-bridge command while the target is active.
     * One permille is the representable floor, not a commissioned motor
     * breakaway duty. Feedback freshness remains the authority for validity.
     */
    if (magnitude == 0LL)
        magnitude = 1LL;

    *out_duty_permille = (int16_t)(output_sign * magnitude);
    return 1U;
}
