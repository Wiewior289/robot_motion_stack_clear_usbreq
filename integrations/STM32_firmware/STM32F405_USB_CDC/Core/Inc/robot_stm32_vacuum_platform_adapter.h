#ifndef ROBOT_STM32_VACUUM_PLATFORM_ADAPTER_H
#define ROBOT_STM32_VACUUM_PLATFORM_ADAPTER_H

#include <stdint.h>

#include "robot_wheel_encoder.h"
#include "robot_wheel_speed_estimator.h"
#include "robot_wheel_direction_tracker.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID  0x01U
#define ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID 0x02U
#define ROBOT_STM32_VACUUM_WHEELS_VALID      0x03U

typedef struct
{
    RobotWheelSpeedEstimatorConfig wheel[2];
} RobotStm32VacuumPlatformAdapterConfig;

typedef struct
{
    RobotWheelSpeedEstimate wheel[2];
    uint32_t sampled_at_us;
    uint8_t valid_mask;
    uint8_t snapshot_valid;
    uint8_t feedback_valid;
} RobotStm32VacuumPlatformFeedback;

typedef struct
{
    RobotWheelEncoder *encoder;
    RobotStm32VacuumPlatformAdapterConfig config;
    RobotWheelDirectionTracker direction[2];
    RobotStm32VacuumPlatformFeedback feedback;
    uint8_t initialized;
} RobotStm32VacuumPlatformAdapter;

/*
 * Binds the already-running TIM5 capture owner and caller-supplied,
 * commissioned wheel estimator configuration. This function does not
 * initialize PWM, touch the L298N, or enable any actuator output.
 */
uint8_t RobotStm32VacuumPlatformAdapter_Init(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoder *encoder,
    const RobotStm32VacuumPlatformAdapterConfig *config);

/*
 * Record the direction only after the corresponding L298N operation
 * confirms that the requested applied direction is active. Use zero for
 * coast or any state whose direction is not known.
 */
uint8_t RobotStm32VacuumPlatformAdapter_SetAppliedDirection(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotWheelEncoderId wheel,
    int8_t applied_direction,
    uint32_t now_us);

/*
 * Takes one atomic left+right encoder snapshot, projects each wheel into
 * its own estimator input, qualifies its direction epoch, and computes
 * both wheel estimates. A return value of 1 means the snapshot was processed;
 * it does not mean that either wheel estimate is valid. The timestamp used
 * for age qualification is captured inside the atomic encoder snapshot.
 */
uint8_t RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
    RobotStm32VacuumPlatformAdapter *adapter);

/* Copy the last coherent pair of wheel estimates. */
uint8_t RobotStm32VacuumPlatformAdapter_GetFeedback(
    const RobotStm32VacuumPlatformAdapter *adapter,
    RobotStm32VacuumPlatformFeedback *out_feedback);

#ifdef __cplusplus
}
#endif

#endif
