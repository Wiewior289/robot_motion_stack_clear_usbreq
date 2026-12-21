#ifndef ROBOT_MOTION_CONTROLLER_H
#define ROBOT_MOTION_CONTROLLER_H

#include <stdint.h>
#include "robot_control_dispatcher.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_MOTION_CONTROLLER_SAFE_STANDBY = 0U,
    ROBOT_MOTION_CONTROLLER_READY,
    ROBOT_MOTION_CONTROLLER_MOVING,
    ROBOT_MOTION_CONTROLLER_STOPPING,
    ROBOT_MOTION_CONTROLLER_STOPPED,
    ROBOT_MOTION_CONTROLLER_FAULT
} RobotMotionControllerState;

typedef enum
{
    ROBOT_MOTION_ARM_REASON_NONE = 0U,
    ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED,
    ROBOT_MOTION_ARM_REASON_FAULT_LATCHED,
    ROBOT_MOTION_ARM_REASON_STOP_IN_PROGRESS,
    ROBOT_MOTION_ARM_REASON_BAD_CONFIGURATION,
    ROBOT_MOTION_ARM_REASON_FEEDBACK_INVALID,
    ROBOT_MOTION_ARM_REASON_PLATFORM_NOT_READY,
    ROBOT_MOTION_ARM_REASON_INTERLOCK_OPEN,
    ROBOT_MOTION_ARM_REASON_PLATFORM_FAULT,
    ROBOT_MOTION_ARM_REASON_NOT_STOPPED,
    ROBOT_MOTION_ARM_REASON_LINK_WATCHDOG
} RobotMotionArmReason;

typedef enum
{
    ROBOT_MOTION_PLATFORM_OK = 0U,
    ROBOT_MOTION_PLATFORM_BUSY,
    ROBOT_MOTION_PLATFORM_ERROR
} RobotMotionPlatformResult;

typedef enum
{
    ROBOT_MOTION_STOP_NONE = 0U,
    ROBOT_MOTION_STOP_COMMAND,
    ROBOT_MOTION_STOP_COMMAND_LEASE,
    ROBOT_MOTION_STOP_LINK_WATCHDOG,
    ROBOT_MOTION_STOP_DISARM
} RobotMotionStopReason;

typedef struct
{
    int32_t linear_velocity_mm_s;
    int32_t angular_velocity_mrad_s;
    uint32_t fault_flags;
    uint8_t feedback_valid;
    uint8_t platform_ready;
    uint8_t interlocks_ok;
    uint8_t stopped;
} RobotMotionPlatformFeedback;

/*
 * Platform adapter boundary.
 *
 * The adapter owns chassis geometry, motor-driver details, PWM/commutation,
 * encoder acquisition and speed estimation. All callbacks must be bounded
 * and non-blocking. No HAL types cross this interface.
 *
 * request_stop() must initiate the platform's commissioned stop behavior.
 * "stopped" in feedback must mean physically stopped within the platform's
 * validated threshold, not merely that a zero setpoint was written.
 */
typedef struct
{
    RobotMotionPlatformResult (*read_feedback)(
        void *context, RobotMotionPlatformFeedback *out_feedback);
    RobotMotionPlatformResult (*apply_body_velocity)(
        void *context, int32_t linear_velocity_mm_s,
        int32_t angular_velocity_mrad_s);
    RobotMotionPlatformResult (*request_stop)(void *context);
} RobotMotionPlatformOps;

typedef struct
{
    uint32_t link_watchdog_timeout_us;
    uint32_t stop_timeout_us;
    uint16_t max_command_valid_for_ms;
    int32_t max_abs_linear_velocity_mm_s;
    int32_t max_abs_angular_velocity_mrad_s;
    int32_t preset_forward_velocity_mm_s;
    int32_t preset_reverse_velocity_mm_s;
    int32_t preset_turn_rate_mrad_s;
    /*
     * Explicit supervised bench-only policy: allow the first ARM from the
     * known zero-output boot state without encoder-derived stopped proof.
     * This does not weaken STOP completion after a wheel has been driven.
     */
    uint8_t bench_allow_initial_arm_without_stop_proof;
} RobotMotionControllerConfig;

typedef void (*RobotMotionDiagnosticObserverFn)(
    void *context, uint32_t timestamp_us, uint16_t event_code,
    uint8_t event_flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3);

typedef struct
{
    RobotControlDispatcher *dispatcher;
    const RobotMotionPlatformOps *platform;
    void *platform_context;
    RobotMotionControllerConfig config;
    RobotMotionPlatformFeedback feedback;
    RobotMotionControllerState state;
    RobotMotionControllerState state_after_stop;
    RobotMotionStopReason stop_reason;
    uint32_t stop_started_us;
    uint32_t active_command_id;
    uint32_t fault_flags;
    uint8_t initialized;
    uint8_t armed;
    uint8_t stop_request_active;
    uint8_t initial_arm_exception_available;
    RobotMotionDiagnosticObserverFn diagnostic_observer;
    void *diagnostic_observer_context;
} RobotMotionController;

uint8_t RobotMotionController_Init(
    RobotMotionController *controller,
    RobotControlDispatcher *dispatcher,
    const RobotMotionPlatformOps *platform,
    void *platform_context,
    const RobotMotionControllerConfig *config);

/* Observer callbacks must be bounded and non-blocking; NULL disables tracing. */
void RobotMotionController_SetDiagnosticObserver(
    RobotMotionController *controller,
    RobotMotionDiagnosticObserverFn observer,
    void *context);

/* ARM is an operator request; the controller remains authoritative. */
uint8_t RobotMotionController_ArmWithReason(
    RobotMotionController *controller, uint32_t now_us,
    RobotMotionArmReason *out_reason);

/* Compatibility wrapper. A heartbeat alone never arms or restarts the robot. */
uint8_t RobotMotionController_Arm(
    RobotMotionController *controller, uint32_t now_us);

/* Disarm revokes command acceptance and starts the platform stop sequence. */
void RobotMotionController_StopForSessionChange(
    RobotMotionController *controller, uint32_t now_us);

void RobotMotionController_Disarm(
    RobotMotionController *controller, uint32_t now_us);

/* Bounded cooperative service. Call from the deterministic control task. */
void RobotMotionController_Step(
    RobotMotionController *controller, uint32_t now_us);

RobotMotionControllerState RobotMotionController_GetState(
    const RobotMotionController *controller);

uint32_t RobotMotionController_GetActiveCommandId(
    const RobotMotionController *controller);

uint32_t RobotMotionController_GetFaultFlags(
    const RobotMotionController *controller);

#ifdef __cplusplus
}
#endif

#endif
