#include "robot_motion_controller.h"

#include <limits.h>
#include <string.h>

#define MOTION_DIAG_EVENT_COMMAND_DEQUEUED 0x0016U
#define MOTION_DIAG_EVENT_APPLY_BODY_VELOCITY_RESULT 0x0017U

static void diagnostic_emit(
    RobotMotionController *controller, uint32_t now_us, uint16_t event_code,
    uint8_t flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3)
{
    if ((controller != NULL) && (controller->diagnostic_observer != NULL))
        controller->diagnostic_observer(
            controller->diagnostic_observer_context, now_us, event_code,
            flags, command_id, arg0, arg1, arg2, arg3);
}

void RobotMotionController_SetDiagnosticObserver(
    RobotMotionController *controller,
    RobotMotionDiagnosticObserverFn observer,
    void *context)
{
    if (controller == NULL)
        return;
    controller->diagnostic_observer = observer;
    controller->diagnostic_observer_context = context;
}

static uint8_t abs_within_limit(int32_t value, int32_t limit)
{
    if (limit <= 0)
        return 0U;
    if (value > limit)
        return 0U;
    if (value < -limit)
        return 0U;
    return 1U;
}

static uint8_t platform_read(RobotMotionController *controller)
{
    RobotMotionPlatformFeedback feedback;

    (void)memset(&feedback, 0, sizeof(feedback));
    if (controller->platform->read_feedback(
            controller->platform_context, &feedback) != ROBOT_MOTION_PLATFORM_OK)
        return 0U;

    controller->feedback = feedback;
    return (feedback.feedback_valid != 0U) ? 1U : 0U;
}

static void enter_fault(RobotMotionController *controller, uint32_t fault_flags)
{
    controller->fault_flags |= (fault_flags != 0U) ? fault_flags : 0x80000000UL;
    controller->armed = 0U;
    controller->state = ROBOT_MOTION_CONTROLLER_FAULT;
    controller->state_after_stop = ROBOT_MOTION_CONTROLLER_FAULT;
    controller->stop_reason = ROBOT_MOTION_STOP_NONE;
    controller->stop_request_active = 0U;
    RobotControlDispatcher_SetMotionControllerReady(controller->dispatcher, 0U);

    /* Best-effort bounded local stop. Fault remains latched if this fails. */
    (void)controller->platform->request_stop(controller->platform_context);
}

static uint8_t begin_stop(RobotMotionController *controller,
                          uint32_t now_us,
                          RobotMotionStopReason reason,
                          RobotMotionControllerState final_state)
{
    if (controller->stop_request_active != 0U)
        return 1U;

    /* The zero-output boot exception cannot be reused after a stop cycle. */
    controller->initial_arm_exception_available = 0U;

    if (controller->platform->request_stop(controller->platform_context) !=
        ROBOT_MOTION_PLATFORM_OK)
    {
        enter_fault(controller, 0x40000000UL);
        return 0U;
    }

    controller->stop_started_us = now_us;
    controller->stop_reason = reason;
    controller->state_after_stop = final_state;
    controller->stop_request_active = 1U;
    controller->state = ROBOT_MOTION_CONTROLLER_STOPPING;
    RobotControlDispatcher_SetMotionStatus(
        controller->dispatcher, (uint8_t)controller->state,
        controller->active_command_id, controller->fault_flags);
    return 1U;
}

uint8_t RobotMotionController_Init(
    RobotMotionController *controller,
    RobotControlDispatcher *dispatcher,
    const RobotMotionPlatformOps *platform,
    void *platform_context,
    const RobotMotionControllerConfig *config)
{
    if ((controller == NULL) || (dispatcher == NULL) || (platform == NULL) ||
        (config == NULL) || (platform->read_feedback == NULL) ||
        (platform->apply_body_velocity == NULL) ||
        (platform->request_stop == NULL) ||
        (config->max_abs_linear_velocity_mm_s < 0) ||
        (config->max_abs_angular_velocity_mrad_s < 0))
        return 0U;

    (void)memset(controller, 0, sizeof(*controller));
    controller->dispatcher = dispatcher;
    controller->platform = platform;
    controller->platform_context = platform_context;
    controller->config = *config;
    controller->initial_arm_exception_available =
        (config->bench_allow_initial_arm_without_stop_proof != 0U) ? 1U : 0U;
    controller->state = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
    controller->state_after_stop = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
    controller->initialized = 1U;
    RobotControlDispatcher_SetMotionControllerReady(dispatcher, 0U);
    RobotControlDispatcher_SetMotionStatus(
        dispatcher, ROBOT_CONTROL_STATE_SAFE_STANDBY, 0U, 0U);
    return 1U;
}

uint8_t RobotMotionController_ArmWithReason(
    RobotMotionController *controller, uint32_t now_us,
    RobotMotionArmReason *out_reason)
{
    RobotMotionArmReason reason = ROBOT_MOTION_ARM_REASON_NONE;

    if ((controller == NULL) || (controller->initialized == 0U))
        reason = ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED;
    else if (controller->dispatcher->session_change_pending != 0U)
        reason = ROBOT_MOTION_ARM_REASON_STOP_IN_PROGRESS;
    else if (controller->state == ROBOT_MOTION_CONTROLLER_FAULT)
        reason = ROBOT_MOTION_ARM_REASON_FAULT_LATCHED;
    else if (controller->stop_request_active != 0U)
        reason = ROBOT_MOTION_ARM_REASON_STOP_IN_PROGRESS;
    else if ((controller->config.link_watchdog_timeout_us == 0U) ||
             (controller->config.stop_timeout_us == 0U) ||
             (controller->config.max_command_valid_for_ms == 0U) ||
             (controller->config.max_abs_linear_velocity_mm_s <= 0) ||
             (controller->config.max_abs_angular_velocity_mrad_s <= 0) ||
             (controller->config.preset_forward_velocity_mm_s <= 0) ||
             (controller->config.preset_reverse_velocity_mm_s <= 0) ||
             (controller->config.preset_turn_rate_mrad_s <= 0) ||
             (controller->config.preset_forward_velocity_mm_s >
                  controller->config.max_abs_linear_velocity_mm_s) ||
             (controller->config.preset_reverse_velocity_mm_s >
                  controller->config.max_abs_linear_velocity_mm_s) ||
             (controller->config.preset_turn_rate_mrad_s >
                  controller->config.max_abs_angular_velocity_mrad_s))
        reason = ROBOT_MOTION_ARM_REASON_BAD_CONFIGURATION;
    else if (platform_read(controller) == 0U)
        reason = ROBOT_MOTION_ARM_REASON_FEEDBACK_INVALID;
    else if (controller->feedback.platform_ready == 0U)
        reason = ROBOT_MOTION_ARM_REASON_PLATFORM_NOT_READY;
    else if (controller->feedback.interlocks_ok == 0U)
        reason = ROBOT_MOTION_ARM_REASON_INTERLOCK_OPEN;
    else if (controller->feedback.fault_flags != 0U)
        reason = ROBOT_MOTION_ARM_REASON_PLATFORM_FAULT;
    else if ((controller->feedback.stopped == 0U) &&
             (controller->initial_arm_exception_available == 0U))
        reason = ROBOT_MOTION_ARM_REASON_NOT_STOPPED;
    else if (RobotControlDispatcher_IsLinkWatchdogExpired(
                 controller->dispatcher, now_us,
                 controller->config.link_watchdog_timeout_us) != 0U)
        reason = ROBOT_MOTION_ARM_REASON_LINK_WATCHDOG;

    if (out_reason != NULL)
        *out_reason = reason;
    if (reason != ROBOT_MOTION_ARM_REASON_NONE)
        return 0U;

    /* The boot-only exception is consumed by the first successful ARM. */
    controller->initial_arm_exception_available = 0U;
    controller->fault_flags = 0U;
    controller->active_command_id = 0U;
    controller->armed = 1U;
    controller->state = ROBOT_MOTION_CONTROLLER_READY;
    controller->stop_reason = ROBOT_MOTION_STOP_NONE;
    RobotControlDispatcher_SetMotionControllerReady(controller->dispatcher, 1U);
    RobotControlDispatcher_SetMotionStatus(
        controller->dispatcher, (uint8_t)controller->state,
        controller->active_command_id, controller->fault_flags);
    return 1U;
}

uint8_t RobotMotionController_Arm(
    RobotMotionController *controller, uint32_t now_us)
{
    return RobotMotionController_ArmWithReason(controller, now_us, NULL);
}


void RobotMotionController_StopForSessionChange(
    RobotMotionController *controller, uint32_t now_us)
{
    if ((controller == NULL) || (controller->initialized == 0U))
        return;

    controller->armed = 0U;
    controller->initial_arm_exception_available = 0U;
    RobotControlDispatcher_SetMotionControllerReady(controller->dispatcher, 0U);
    if (controller->state == ROBOT_MOTION_CONTROLLER_FAULT)
        return;

    if (controller->state == ROBOT_MOTION_CONTROLLER_STOPPING)
    {
        controller->state_after_stop = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
        return;
    }

    if ((controller->state == ROBOT_MOTION_CONTROLLER_MOVING) ||
        (controller->state == ROBOT_MOTION_CONTROLLER_READY))
    {
        (void)begin_stop(controller, now_us, ROBOT_MOTION_STOP_COMMAND,
                         ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    }
    else
    {
        controller->state = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
        controller->state_after_stop = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
        RobotControlDispatcher_SetMotionStatus(
            controller->dispatcher, (uint8_t)controller->state,
            controller->active_command_id, controller->fault_flags);
    }
}

void RobotMotionController_Disarm(
    RobotMotionController *controller, uint32_t now_us)
{
    if ((controller == NULL) || (controller->initialized == 0U))
        return;

    controller->armed = 0U;
    controller->initial_arm_exception_available = 0U;
    RobotControlDispatcher_SetMotionControllerReady(controller->dispatcher, 0U);
    if ((controller->state == ROBOT_MOTION_CONTROLLER_MOVING) ||
        (controller->state == ROBOT_MOTION_CONTROLLER_READY))
    {
        (void)begin_stop(controller, now_us, ROBOT_MOTION_STOP_DISARM,
                         ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    }
    else if (controller->state == ROBOT_MOTION_CONTROLLER_STOPPING)
    {
        /* Preserve the active local stop sequence; only change its terminal state. */
        controller->state_after_stop = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
    }
    else if (controller->state != ROBOT_MOTION_CONTROLLER_FAULT)
    {
        controller->state = ROBOT_MOTION_CONTROLLER_SAFE_STANDBY;
    }

    RobotControlDispatcher_SetMotionStatus(
        controller->dispatcher, (uint8_t)controller->state,
        controller->active_command_id, controller->fault_flags);
}

static uint8_t resolve_command_velocity(
    const RobotMotionController *controller,
    const RobotControlMotionCommand *command,
    int32_t *out_linear,
    int32_t *out_angular)
{
    if ((controller == NULL) || (command == NULL) ||
        (out_linear == NULL) || (out_angular == NULL))
        return 0U;

    *out_linear = 0;
    *out_angular = 0;

    switch (command->command_code)
    {
        case ROBOT_CONTROL_COMMAND_SET_MOTION:
            *out_linear = command->linear_velocity_mm_s;
            *out_angular = command->angular_velocity_mrad_s;
            return 1U;
        case ROBOT_CONTROL_INTERNAL_PRESET_FORWARD:
            *out_linear = controller->config.preset_forward_velocity_mm_s;
            return (*out_linear > 0) ? 1U : 0U;
        case ROBOT_CONTROL_INTERNAL_PRESET_BACKWARD:
            *out_linear = -controller->config.preset_reverse_velocity_mm_s;
            return (*out_linear < 0) ? 1U : 0U;
        case ROBOT_CONTROL_INTERNAL_PRESET_TURN_LEFT:
            *out_angular = controller->config.preset_turn_rate_mrad_s;
            return (*out_angular > 0) ? 1U : 0U;
        case ROBOT_CONTROL_INTERNAL_PRESET_TURN_RIGHT:
            *out_angular = -controller->config.preset_turn_rate_mrad_s;
            return (*out_angular < 0) ? 1U : 0U;
        default:
            return 0U;
    }
}

static void process_command(RobotMotionController *controller,
                            uint32_t now_us)
{
    RobotControlQueuedCommand queued;
    int32_t target_linear_velocity;
    int32_t target_angular_velocity;
    RobotMotionPlatformResult apply_result;

    if (RobotControlDispatcher_TakeNextCommand(
            controller->dispatcher, &queued) == 0U)
        return;

    diagnostic_emit(controller, now_us, MOTION_DIAG_EVENT_COMMAND_DEQUEUED,
        0U, queued.command.command_id,
        queued.command.command_code, queued.command.valid_for_ms,
        queued.session_id, queued.accepted_at_us);

    if (queued.command.command_code == ROBOT_CONTROL_COMMAND_STOP)
    {
        controller->active_command_id = queued.command.command_id;
        (void)begin_stop(controller, now_us, ROBOT_MOTION_STOP_COMMAND,
                         ROBOT_MOTION_CONTROLLER_STOPPED);
        return;
    }

    if (resolve_command_velocity(controller, &queued.command,
                                 &target_linear_velocity,
                                 &target_angular_velocity) == 0U)
    {
        enter_fault(controller, 0x04000000UL);
        return;
    }

    if ((controller->armed == 0U) ||
        ((controller->state != ROBOT_MOTION_CONTROLLER_READY) &&
         (controller->state != ROBOT_MOTION_CONTROLLER_MOVING) &&
         (controller->state != ROBOT_MOTION_CONTROLLER_STOPPED)) ||
        (RobotControlDispatcher_IsCommandLeaseExpired(
            controller->dispatcher, now_us) != 0U))
    {
        (void)begin_stop(controller, now_us, ROBOT_MOTION_STOP_COMMAND_LEASE,
                         ROBOT_MOTION_CONTROLLER_STOPPED);
        return;
    }

    if ((queued.command.valid_for_ms == 0U) ||
        (queued.command.valid_for_ms > controller->config.max_command_valid_for_ms) ||
        (abs_within_limit(target_linear_velocity,
                          controller->config.max_abs_linear_velocity_mm_s) == 0U) ||
        (abs_within_limit(target_angular_velocity,
                          controller->config.max_abs_angular_velocity_mrad_s) == 0U))
    {
        controller->active_command_id = queued.command.command_id;
        (void)begin_stop(controller, now_us, ROBOT_MOTION_STOP_COMMAND_LEASE,
                         ROBOT_MOTION_CONTROLLER_STOPPED);
        return;
    }

    if ((controller->feedback.interlocks_ok == 0U) ||
        (controller->feedback.fault_flags != 0U))
    {
        enter_fault(controller, controller->feedback.fault_flags);
        return;
    }

    apply_result = controller->platform->apply_body_velocity(
        controller->platform_context,
        target_linear_velocity,
        target_angular_velocity);
    diagnostic_emit(controller, now_us,
        MOTION_DIAG_EVENT_APPLY_BODY_VELOCITY_RESULT,
        2U,
        queued.command.command_id, target_linear_velocity,
        target_angular_velocity, (uint32_t)apply_result, 0xFFFFFFFFUL);
    if (apply_result != ROBOT_MOTION_PLATFORM_OK)
    {
        enter_fault(controller, 0x20000000UL);
        return;
    }

    controller->active_command_id = queued.command.command_id;
    controller->state = ROBOT_MOTION_CONTROLLER_MOVING;
    controller->stop_reason = ROBOT_MOTION_STOP_NONE;
    RobotControlDispatcher_SetMotionStatus(
        controller->dispatcher, (uint8_t)controller->state,
        controller->active_command_id, controller->fault_flags);
}

void RobotMotionController_Step(
    RobotMotionController *controller, uint32_t now_us)
{
    if ((controller == NULL) || (controller->initialized == 0U))
        return;

    /*
     * A fault is terminal for motion. A later P0 STOP is still accepted by
     * the dispatcher while readiness is revoked; consume that slot here so
     * it cannot remain queued and trigger a controller step every tick.
     * enter_fault() already issued the local stop, so do not restart it.
     */
    if (controller->state == ROBOT_MOTION_CONTROLLER_FAULT)
    {
        if ((controller->dispatcher != NULL) &&
            (controller->dispatcher->stop_slot.valid != 0U))
        {
            RobotControlQueuedCommand discarded_stop;
            (void)RobotControlDispatcher_TakeNextCommand(
                controller->dispatcher, &discarded_stop);
        }
        return;
    }

    /*
     * P0 STOP must be serviced before readiness/feedback checks. A DISARMED
     * controller can still have an actuator target to cancel, and a failed
     * feedback read must never prevent the local stop request from being issued.
     */
    if (controller->dispatcher->stop_slot.valid != 0U)
    {
        RobotControlQueuedCommand queued_stop;

        if ((RobotControlDispatcher_TakeNextCommand(
                 controller->dispatcher, &queued_stop) != 0U) &&
            (queued_stop.command.command_code == ROBOT_CONTROL_COMMAND_STOP))
        {
            controller->active_command_id = queued_stop.command.command_id;
            /*
             * P0 STOP cancels motion, not ARM authority. Keep the current
             * authorization so a fresh SET_MOTION can be accepted after
             * feedback-qualified STOPPED. DISARM/session loss own revocation.
             */
            (void)begin_stop(controller, now_us, ROBOT_MOTION_STOP_COMMAND,
                (controller->armed != 0U) ?
                    ROBOT_MOTION_CONTROLLER_STOPPED :
                    ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
        }
    }

    if (platform_read(controller) == 0U)
    {
        /*
         * During STOPPING, feedback loss must not be reclassified as the
         * ordinary armed-feedback fault. Give the local stop sequence its
         * configured timeout, then latch the stop-feedback fault.
         */
        if ((controller->state == ROBOT_MOTION_CONTROLLER_STOPPING) &&
            (controller->config.stop_timeout_us != 0U) &&
            ((uint32_t)(now_us - controller->stop_started_us) >=
             controller->config.stop_timeout_us))
        {
            enter_fault(controller, 0x08000000UL);
        }
        else if (controller->state != ROBOT_MOTION_CONTROLLER_STOPPING &&
                 (controller->armed != 0U))
        {
            enter_fault(controller, 0x10000000UL);
        }
        return;
    }

    if ((controller->armed != 0U) &&
        ((controller->feedback.fault_flags != 0U) ||
         (controller->feedback.interlocks_ok == 0U)))
    {
        enter_fault(controller, controller->feedback.fault_flags);
        return;
    }

    if (controller->state == ROBOT_MOTION_CONTROLLER_STOPPING)
    {
        if (controller->feedback.stopped != 0U)
        {
            controller->stop_request_active = 0U;
            controller->state = controller->state_after_stop;
            controller->stop_reason = ROBOT_MOTION_STOP_NONE;
            if (controller->state == ROBOT_MOTION_CONTROLLER_SAFE_STANDBY)
            {
                controller->armed = 0U;
                RobotControlDispatcher_SetMotionControllerReady(
                    controller->dispatcher, 0U);
            }
            RobotControlDispatcher_SetMotionStatus(
                controller->dispatcher, (uint8_t)controller->state,
                controller->active_command_id, controller->fault_flags);
            return;
        }

        if ((uint32_t)(now_us - controller->stop_started_us) >=
            controller->config.stop_timeout_us)
        {
            enter_fault(controller, 0x08000000UL);
        }
        return;
    }

    if (controller->armed != 0U)
    {
        if (RobotControlDispatcher_IsLinkWatchdogExpired(
                controller->dispatcher, now_us,
                controller->config.link_watchdog_timeout_us) != 0U)
        {
            controller->armed = 0U;
            RobotControlDispatcher_SetMotionControllerReady(
                controller->dispatcher, 0U);
            (void)begin_stop(controller, now_us,
                             ROBOT_MOTION_STOP_LINK_WATCHDOG,
                             ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
            return;
        }

        if ((controller->state == ROBOT_MOTION_CONTROLLER_MOVING) &&
            (RobotControlDispatcher_IsCommandLeaseExpired(
                controller->dispatcher, now_us) != 0U))
        {
            (void)begin_stop(controller, now_us,
                             ROBOT_MOTION_STOP_COMMAND_LEASE,
                             ROBOT_MOTION_CONTROLLER_STOPPED);
            return;
        }
    }

    if ((controller->armed != 0U) &&
        ((controller->state == ROBOT_MOTION_CONTROLLER_READY) ||
         (controller->state == ROBOT_MOTION_CONTROLLER_MOVING) ||
         (controller->state == ROBOT_MOTION_CONTROLLER_STOPPED)))
        process_command(controller, now_us);
}

RobotMotionControllerState RobotMotionController_GetState(
    const RobotMotionController *controller)
{
    return (controller != NULL) ? controller->state :
           ROBOT_MOTION_CONTROLLER_FAULT;
}

uint32_t RobotMotionController_GetActiveCommandId(
    const RobotMotionController *controller)
{
    return (controller != NULL) ? controller->active_command_id : 0U;
}

uint32_t RobotMotionController_GetFaultFlags(
    const RobotMotionController *controller)
{
    return (controller != NULL) ? controller->fault_flags : 0x80000000UL;
}
