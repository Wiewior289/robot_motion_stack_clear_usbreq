#ifndef ROBOT_STM32_VACUUM_PLATFORM_ADAPTER_H
#define ROBOT_STM32_VACUUM_PLATFORM_ADAPTER_H

#include <stdint.h>

#include "robot_wheel_encoder.h"
#include "robot_wheel_speed_estimator.h"
#include "robot_wheel_direction_tracker.h"
#include "robot_differential_drive.h"
#include "robot_adaptive_wheel_duty.h"
#include "robot_l298n_drive.h"
#include "robot_wheel_output_sequencer.h"
#include "robot_wheel_stop_qualifier.h"
#include "robot_wheel_startup_acquisition.h"
#include "robot_motion_controller.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_STM32_VACUUM_WHEEL_LEFT_VALID  0x01U
#define ROBOT_STM32_VACUUM_WHEEL_RIGHT_VALID 0x02U
#define ROBOT_STM32_VACUUM_WHEELS_VALID      0x03U
#define ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE 350U

typedef struct
{
    RobotWheelSpeedEstimatorConfig wheel[2];
    RobotDifferentialDriveConfig differential_drive;
    RobotWheelStopQualifierConfig stop[2];
    RobotWheelStartupAcquisitionConfig startup[2];
} RobotStm32VacuumPlatformAdapterConfig;

typedef enum
{
    ROBOT_STM32_TRACTION_FAULT_FEEDBACK_SNAPSHOT_FAILED = 1U,
    ROBOT_STM32_TRACTION_FAULT_SERVICE_CLOCK_INVALID = 2U,
    ROBOT_STM32_TRACTION_FAULT_ACTIVE_FEEDBACK_LOST = 3U,
    ROBOT_STM32_TRACTION_FAULT_READY_FEEDBACK_LOST = 4U,
    ROBOT_STM32_TRACTION_FAULT_FIRST_EDGE_TIMEOUT = 5U,
    ROBOT_STM32_TRACTION_FAULT_PERIOD_TIMEOUT = 6U,
    ROBOT_STM32_TRACTION_FAULT_STARTUP_RESULT_INVALID = 7U,
    ROBOT_STM32_TRACTION_FAULT_SHARED_HANDOFF_FAILED = 8U,
    ROBOT_STM32_TRACTION_FAULT_PI_INTERVAL_INVALID = 9U,
    ROBOT_STM32_TRACTION_FAULT_PI_UPDATE_FAILED = 10U,
    ROBOT_STM32_TRACTION_FAULT_OUTPUT_APPLY_FAILED = 11U
} RobotStm32TractionFaultCause;

#define ROBOT_STM32_TRACTION_FAULT_WHEEL_GLOBAL 0xFFU

typedef enum
{
    WHEEL_CONTROL_INACTIVE = 0U,
    WHEEL_CONTROL_STARTUP,
    WHEEL_CONTROL_CLOSED_LOOP,
    WHEEL_CONTROL_FAULT
} WheelControlMode;

typedef struct
{
    RobotWheelSpeedEstimate wheel[2];
    uint32_t sampled_at_us;
    uint8_t valid_mask;
    uint8_t active_mask;
    uint8_t snapshot_valid;
    uint8_t feedback_valid; /* complete-pair validity for odometry */
    uint8_t control_valid;  /* every active wheel has valid signed feedback */
} RobotStm32VacuumPlatformFeedback;

typedef struct
{
    int32_t requested_linear_velocity_mm_s;
    int32_t requested_angular_velocity_mrad_s;
    int32_t target_wheel_speed_mm_s[2];
    int16_t wheel_duty_permille[2];
    uint32_t updated_at_us;
    uint8_t target_valid;
    uint8_t control_valid;
    uint8_t active_mask;
} RobotStm32VacuumPlatformControlOutput;

typedef struct
{
    RobotWheelEncoder *encoder;
    RobotStm32VacuumPlatformAdapterConfig config;
    RobotWheelDirectionTracker direction[2];
    RobotWheelOutputSequencer output_sequence[2];
    RobotWheelStopQualifier stop_qualifier[2];
    RobotL298nDrive *drive;
    uint32_t reversal_deadtime_us;
    RobotStm32VacuumPlatformFeedback feedback;
    RobotDifferentialDriveWheelState pi_state[2]; /* legacy split-API PI */
    RobotAdaptiveWheelDutyState adaptive_duty[2]; /* production traction service */
    RobotStm32VacuumPlatformControlOutput control;
    uint32_t last_pi_update_us;
    uint8_t pi_clock_valid;
    uint8_t drive_attached;
    uint8_t drive_started;
    uint8_t output_fault;
    RobotWheelStartupAcquisition startup_acquisition[2];
    WheelControlMode wheel_mode[2];
    int32_t managed_target_mm_s[2];
    uint32_t last_service_timestamp_us;
    uint8_t startup_baseline_pending[2];
    uint8_t startup_output_logged[2];
    uint8_t service_clock_valid;
    uint8_t active_mask;
    uint8_t handoff_complete;
    uint8_t traction_fault_latched;
    uint8_t initialized;
    RobotMotionDiagnosticObserverFn diagnostic_observer;
    void *diagnostic_observer_context;
} RobotStm32VacuumPlatformAdapter;

void RobotStm32VacuumPlatformAdapter_SetDiagnosticObserver(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotMotionDiagnosticObserverFn observer,
    void *context);

/*
 * Binds the already-running TIM5 capture owner and caller-supplied,
 * commissioned wheel estimator configuration. This function does not
 * initialize PWM, touch the L298N, or enable any actuator output. The caller
 * must zero-initialize the adapter object and call Init only once; re-init is
 * rejected so an attached/started drive cannot be orphaned.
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
/* Refresh per-wheel estimates; feedback_valid is complete-pair odometry only. */
uint8_t RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
    RobotStm32VacuumPlatformAdapter *adapter);

/* Store a body-velocity request as left/right wheel targets; no motor output. */
uint8_t RobotStm32VacuumPlatformAdapter_SetBodyVelocityTarget(
    RobotStm32VacuumPlatformAdapter *adapter,
    int32_t linear_velocity_mm_s,
    int32_t angular_velocity_mrad_s);

/* Runtime RAM configuration only. Does not write PWM/GPIO and requires idle wheels. */
uint8_t RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(
    RobotStm32VacuumPlatformAdapter *adapter,
    uint16_t left_permille, uint16_t right_permille);

/* Resets temporary tuning to the compiled default (350/350 permille) on USB/CZAR session rollover. */
uint8_t RobotStm32VacuumPlatformAdapter_ResetStartupDutyPermille(
    RobotStm32VacuumPlatformAdapter *adapter);

/*
 * Run PI only for nonzero-target wheels with valid signed feedback and a
 * bounded nonzero dt. A zero-target wheel is excluded; complete-pair
 * feedback_valid remains reserved for odometry.
 */
uint8_t RobotStm32VacuumPlatformAdapter_UpdateWheelControl(
    RobotStm32VacuumPlatformAdapter *adapter);

/* Copy target and duty requests; control_valid qualifies the duty fields. */
uint8_t RobotStm32VacuumPlatformAdapter_GetControlOutput(
    const RobotStm32VacuumPlatformAdapter *adapter,
    RobotStm32VacuumPlatformControlOutput *out_control);

/*
 * Attach an initialized but not-started L298N driver. The reversal deadtime
 * is required, bounded, and must be commissioned for the real motor/chassis.
 * This call does not start PWM.
 */
uint8_t RobotStm32VacuumPlatformAdapter_AttachDrive(
    RobotStm32VacuumPlatformAdapter *adapter,
    RobotL298nDrive *drive,
    uint32_t reversal_deadtime_us);

/* Explicitly starts both PWM channels at zero; never called by Init(). */
uint8_t RobotStm32VacuumPlatformAdapter_StartDrive(
    RobotStm32VacuumPlatformAdapter *adapter);

/*
 * Apply the latest valid PI duty pair through the non-blocking per-wheel
 * reversal sequencers. Invalid control feedback requests coast. No waits.
 */
uint8_t RobotStm32VacuumPlatformAdapter_ApplyDriveOutput(
    RobotStm32VacuumPlatformAdapter *adapter);

/*
 * Production traction service: one atomic encoder pair snapshot, both wheel
 * estimates, per-wheel modes/startup acquisition, independent adaptive duty handoff,
 * and output sequencing/application. Call at a bounded fixed cadence. Do not
 * combine this API with split feedback/PI/output calls in the production loop.
 */
uint8_t RobotStm32VacuumPlatformAdapter_Service(
    RobotStm32VacuumPlatformAdapter *adapter);

uint8_t RobotStm32VacuumPlatformAdapter_GetOutputFault(
    const RobotStm32VacuumPlatformAdapter *adapter);

/* Copy the last coherent pair of wheel estimates. */
/*
 * RobotMotionPlatformOps bridge. These callbacks are source-level adapters only:
 * readiness/interlocks/stopped remain false until their physical contracts are
 * implemented and commissioned. apply_body_velocity stores a target; the
 * deterministic platform service must run feedback, PI and output steps.
 */
const RobotMotionPlatformOps *
RobotStm32VacuumPlatformAdapter_GetMotionPlatformOps(void);

RobotMotionPlatformResult
RobotStm32VacuumPlatformAdapter_ReadMotionFeedback(
    void *context,
    RobotMotionPlatformFeedback *out_feedback);

RobotMotionPlatformResult
RobotStm32VacuumPlatformAdapter_ApplyBodyVelocity(
    void *context,
    int32_t linear_velocity_mm_s,
    int32_t angular_velocity_mrad_s);

RobotMotionPlatformResult
RobotStm32VacuumPlatformAdapter_RequestStop(void *context);

uint8_t RobotStm32VacuumPlatformAdapter_GetFeedback(
    const RobotStm32VacuumPlatformAdapter *adapter,
    RobotStm32VacuumPlatformFeedback *out_feedback);

#ifdef __cplusplus
}
#endif

#endif
