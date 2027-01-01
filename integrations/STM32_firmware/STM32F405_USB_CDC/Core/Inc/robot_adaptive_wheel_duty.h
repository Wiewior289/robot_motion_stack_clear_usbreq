#ifndef ROBOT_ADAPTIVE_WHEEL_DUTY_H
#define ROBOT_ADAPTIVE_WHEEL_DUTY_H

#include <stdint.h>
#include "robot_wheel_speed_estimator.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Supervised vacuum bench only; not qualified for mower BLDC. */
#define ROBOT_ADAPTIVE_DUTY_STEP_PERMILLE 25U
#define ROBOT_ADAPTIVE_DUTY_PERIOD_TOLERANCE_PERCENT 2U
#define ROBOT_ADAPTIVE_DUTY_MIN_CORRECTION_WINDOW_US 10000U
#define ROBOT_ADAPTIVE_DUTY_RECOVERY_STEP_PERMILLE 50U
#define ROBOT_ADAPTIVE_DUTY_RECOVERY_TOLERANCE_PERCENT 20U
#define ROBOT_ADAPTIVE_DUTY_RECOVERY_MIN_WINDOW_US 5000U

typedef struct {
    uint16_t duty_magnitude_permille;
    uint32_t last_correction_timestamp_us;
    uint32_t last_pulse_count;
    int8_t direction;
    uint8_t active;
    /* Telemetry only; reset at each Begin/Reset. Counts actual duty changes. */
    uint8_t last_correction_kind; /* 0 none, 1 normal up, 2 normal down, 3 recovery */
    int16_t last_correction_delta_permille;
    uint32_t normal_up_count, normal_down_count, recovery_count;
} RobotAdaptiveWheelDutyState;

uint32_t RobotAdaptiveWheelDuty_ExpectedPeriodUs(
    const RobotWheelSpeedEstimatorConfig *encoder_config, int32_t target_mm_s);

uint8_t RobotAdaptiveWheelDuty_Begin(
    RobotAdaptiveWheelDutyState *state,
    int32_t target_mm_s, int16_t applied_duty_permille,
    uint32_t pulse_count, uint32_t now_us, uint16_t max_pwm_permille);

void RobotAdaptiveWheelDuty_Reset(RobotAdaptiveWheelDutyState *state);

uint8_t RobotAdaptiveWheelDuty_Step(
    RobotAdaptiveWheelDutyState *state,
    const RobotWheelSpeedEstimatorConfig *encoder_config,
    int32_t target_mm_s,
    const RobotWheelSpeedEstimate *feedback,
    uint32_t now_us,
    uint16_t max_pwm_permille,
    int16_t *out_signed_duty_permille);

#ifdef __cplusplus
}
#endif

#endif
