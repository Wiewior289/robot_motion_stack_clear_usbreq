#ifndef ROBOT_WHEEL_SPEED_ESTIMATOR_H
#define ROBOT_WHEEL_SPEED_ESTIMATOR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_WHEEL_SPEED_INVALID = 0U,
    ROBOT_WHEEL_SPEED_NO_EDGE,
    ROBOT_WHEEL_SPEED_NO_PERIOD,
    ROBOT_WHEEL_SPEED_VALID,
    ROBOT_WHEEL_SPEED_STALE,
    ROBOT_WHEEL_SPEED_DIRECTION_UNKNOWN
} RobotWheelSpeedStatus;

/* HAL-independent projection of one wheel's encoder snapshot. */
typedef struct
{
    uint32_t pulse_count;
    uint32_t pulse_period_us;
    uint32_t last_edge_timestamp_us;
    uint8_t edge_seen;
    uint8_t capture_active;
} RobotWheelSpeedInput;

typedef struct
{
    uint32_t counts_per_revolution;
    uint32_t wheel_circumference_um;
    uint32_t max_edge_age_us;
} RobotWheelSpeedEstimatorConfig;

typedef struct
{
    RobotWheelSpeedStatus status;
    uint32_t pulse_count;
    uint32_t pulse_period_us;
    uint32_t edge_age_us;
    uint32_t speed_magnitude_mm_s;
    int32_t signed_speed_mm_s;
} RobotWheelSpeedEstimate;

/*
 * Calculate one wheel's speed from the most recent TIM5 capture period.
 *
 * The current board config uses 1 MHz TIM5 and TIM2 counters. Therefore
 * pulse_period_us and last_edge_timestamp_us share microsecond units.
 *
 * inferred_direction must be -1, 0 or +1 and comes from the adapter's
 * applied H-bridge state, not from the single-channel encoder.
 *
 * NO_EDGE / NO_PERIOD / STALE / DIRECTION_UNKNOWN are not valid signed
 * velocity feedback. In particular, this API never reports physical STOP:
 * absence of pulses is not proof that the wheel is stationary.
 *
 * Returns 1 when the input/configuration was structurally valid and an
 * estimate status was produced. Returns 0 for invalid arguments/config.
 */
uint8_t RobotWheelSpeedEstimator_Estimate(
    const RobotWheelSpeedEstimatorConfig *config,
    const RobotWheelSpeedInput *input,
    uint32_t now_us,
    int8_t inferred_direction,
    RobotWheelSpeedEstimate *out_estimate);

#ifdef __cplusplus
}
#endif

#endif
