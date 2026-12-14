#include "robot_differential_drive.h"

#include <limits.h>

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

void RobotDifferentialDrive_ResetWheel(
    RobotDifferentialDriveWheelState *state)
{
    if (state != 0)
        state->integral_permille = 0;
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
    int64_t proportional;
    int64_t integral_delta;
    int64_t candidate_integral;
    int64_t raw_output;
    int64_t max_output;
    int64_t integral_limit;
    uint8_t integrate;

    if ((config == 0) || (state == 0) || (out_duty_permille == 0) ||
        (config->max_wheel_speed_mm_s <= 0) ||
        (config->max_pwm_permille == 0U) ||
        (config->max_pwm_permille > ROBOT_DIFF_DRIVE_DUTY_MAX_PERMILLE) ||
        (config->integral_limit_permille < 0) ||
        (elapsed_us == 0U) ||
        (config->max_update_interval_us == 0U) ||
        (elapsed_us > config->max_update_interval_us))
    {
        if (out_duty_permille != 0)
            *out_duty_permille = 0;
        return 0U;
    }

    if (target_speed_mm_s == 0)
    {
        state->integral_permille = 0;
        *out_duty_permille = 0;
        return 1U;
    }

    target_speed_mm_s = clamp_i32(target_speed_mm_s,
                                  config->max_wheel_speed_mm_s);
    measured_speed_mm_s = clamp_i32(measured_speed_mm_s,
                                     config->max_wheel_speed_mm_s);
    error = (int64_t)target_speed_mm_s -
            (int64_t)measured_speed_mm_s;

    proportional = (error * (int64_t)config->kp_q8) / 256LL;
    integral_delta =
        (error * (int64_t)config->ki_q8 * (int64_t)elapsed_us) /
        256000000LL;

    integral_limit = (int64_t)config->integral_limit_permille;
    candidate_integral =
        (int64_t)state->integral_permille + integral_delta;
    if (candidate_integral > integral_limit)
        candidate_integral = integral_limit;
    if (candidate_integral < -integral_limit)
        candidate_integral = -integral_limit;

    max_output = (int64_t)config->max_pwm_permille;
    raw_output = proportional + candidate_integral;

    /*
     * Conditional integration: do not accumulate farther into saturation.
     * Integration is still allowed when error would pull output back inward.
     */
    integrate = 1U;
    if ((raw_output > max_output) && (error > 0))
        integrate = 0U;
    else if ((raw_output < -max_output) && (error < 0))
        integrate = 0U;

    if (integrate != 0U)
    {
        state->integral_permille = (int32_t)candidate_integral;
        raw_output = proportional + candidate_integral;
    }
    else
    {
        raw_output = proportional + (int64_t)state->integral_permille;
    }

    if (raw_output > max_output)
        raw_output = max_output;
    if (raw_output < -max_output)
        raw_output = -max_output;

    *out_duty_permille = (int16_t)raw_output;
    return 1U;
}
