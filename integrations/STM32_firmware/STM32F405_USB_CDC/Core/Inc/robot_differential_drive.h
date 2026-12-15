#ifndef ROBOT_DIFFERENTIAL_DRIVE_H
#define ROBOT_DIFFERENTIAL_DRIVE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_DIFF_DRIVE_DUTY_MAX_PERMILLE 1000U

typedef struct
{
    uint32_t track_width_mm;
    int32_t max_wheel_speed_mm_s;
    uint16_t max_pwm_permille;
    uint16_t kp_q8;
    uint16_t ki_q8;
    int32_t integral_limit_permille;
    uint32_t max_update_interval_us;
} RobotDifferentialDriveConfig;

typedef struct
{
    int32_t integral_permille;
} RobotDifferentialDriveWheelState;

/*
 * Body command units:
 *   linear velocity: mm/s
 *   angular velocity: mrad/s
 * Positive angular velocity means an in-place turn to the left (CCW).
 *
 * Wheel targets use the standard differential-drive convention:
 *   left  = v - omega * track_width / 2
 *   right = v + omega * track_width / 2
 */
uint8_t RobotDifferentialDrive_ComputeWheelTargets(
    const RobotDifferentialDriveConfig *config,
    int32_t linear_velocity_mm_s,
    int32_t angular_velocity_mrad_s,
    int32_t *out_left_mm_s,
    int32_t *out_right_mm_s);

void RobotDifferentialDrive_ResetWheel(
    RobotDifferentialDriveWheelState *state);

/* Track an existing signed duty for bumpless startup-to-PI handoff. */
uint8_t RobotDifferentialDrive_TrackWheelPI(
    const RobotDifferentialDriveConfig *config,
    RobotDifferentialDriveWheelState *state,
    int32_t target_speed_mm_s,
    int32_t measured_speed_mm_s,
    int16_t tracked_duty_permille);

/*
 * Feed-forward + PI wheel-speed regulator. The signed encoder measurement is
 * projected onto the requested direction; reverse physical motion therefore
 * increases error. Feed-forward is the nominal linear target-speed/PWM map.
 * Output sign always follows the target and magnitude is clamped to 0..max PWM;
 * this regulator never requests a direction reversal to correct overspeed.
 */
uint8_t RobotDifferentialDrive_UpdateWheelPI(
    const RobotDifferentialDriveConfig *config,
    RobotDifferentialDriveWheelState *state,
    int32_t target_speed_mm_s,
    int32_t measured_speed_mm_s,
    uint32_t elapsed_us,
    int16_t *out_duty_permille);

#ifdef __cplusplus
}
#endif

#endif
