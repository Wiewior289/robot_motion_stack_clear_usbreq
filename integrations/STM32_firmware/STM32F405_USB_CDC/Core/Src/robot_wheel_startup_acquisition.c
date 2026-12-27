#include "robot_wheel_startup_acquisition.h"

#include <limits.h>
#include <stddef.h>

static void advance_startup_duty_ramp(
    RobotWheelStartupAcquisition *acquisition,
    uint32_t now_us)
{
    uint32_t next_duty;

    if ((acquisition->current_duty_permille >=
         ROBOT_WHEEL_STARTUP_RAMP_MAX_PERMILLE) ||
        ((uint32_t)(now_us - acquisition->last_duty_step_at_us) <
         ROBOT_WHEEL_STARTUP_DUTY_STEP_INTERVAL_US))
        return;

    next_duty = (uint32_t)acquisition->current_duty_permille +
                ROBOT_WHEEL_STARTUP_DUTY_STEP_PERMILLE;
    acquisition->current_duty_permille =
        (next_duty > ROBOT_WHEEL_STARTUP_RAMP_MAX_PERMILLE) ?
        ROBOT_WHEEL_STARTUP_RAMP_MAX_PERMILLE : (uint16_t)next_duty;
    acquisition->last_duty_step_at_us = now_us;
}

uint8_t RobotWheelStartupAcquisition_ValidateConfig(
    const RobotWheelStartupAcquisitionConfig *config)
{
    if ((config == NULL) ||
        (config->startup_duty_permille > ROBOT_WHEEL_STARTUP_DUTY_MAX_PERMILLE) ||
        (config->first_edge_timeout_us == 0U) ||
        (config->first_edge_timeout_us > (uint32_t)INT32_MAX) ||
        (config->pulse_period_timeout_us == 0U) ||
        (config->pulse_period_timeout_us > (uint32_t)INT32_MAX))
        return 0U;

    return 1U;
}

uint8_t RobotWheelStartupAcquisition_Begin(
    RobotWheelStartupAcquisition *acquisition,
    const RobotWheelStartupAcquisitionConfig *config,
    uint32_t baseline_pulse_count,
    uint32_t now_us)
{
    if ((acquisition == NULL) ||
        (RobotWheelStartupAcquisition_ValidateConfig(config) == 0U))
        return 0U;

    acquisition->baseline_pulse_count = baseline_pulse_count;
    acquisition->started_at_us = now_us;
    acquisition->first_edge_at_us = 0U;
    acquisition->last_duty_step_at_us = now_us;
    acquisition->current_duty_permille =
        (config->startup_duty_permille > ROBOT_WHEEL_STARTUP_RAMP_MAX_PERMILLE) ?
        ROBOT_WHEEL_STARTUP_RAMP_MAX_PERMILLE : config->startup_duty_permille;
    acquisition->status = ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE;
    return 1U;
}

RobotWheelStartupAcquisitionResult RobotWheelStartupAcquisition_Update(
    RobotWheelStartupAcquisition *acquisition,
    const RobotWheelStartupAcquisitionConfig *config,
    uint32_t pulse_count,
    uint32_t last_edge_timestamp_us,
    uint8_t feedback_valid,
    uint32_t now_us)
{
    uint32_t elapsed_us;

    if ((acquisition == NULL) ||
        (RobotWheelStartupAcquisition_ValidateConfig(config) == 0U) ||
        (feedback_valid > 1U))
        return ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT;

    if (acquisition->status == ROBOT_WHEEL_STARTUP_READY)
        return ROBOT_WHEEL_STARTUP_OK;

    if (acquisition->status == ROBOT_WHEEL_STARTUP_FAULT)
        return ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT;

    if ((acquisition->status != ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE) &&
        (acquisition->status != ROBOT_WHEEL_STARTUP_WAIT_PERIOD))
        return ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT;

    if (acquisition->status == ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE)
    {
        if ((uint32_t)(pulse_count - acquisition->baseline_pulse_count) != 0U)
        {
            /*
             * The edge can be captured between the pre-output baseline
             * snapshot and successful PWM application. Treat that tiny
             * interval as the start boundary, not as time before startup.
             *
             * Use the capture timestamp rather than the service-loop time:
             * a pulse captured before the deadline must not be rejected just
             * because the 1 kHz service observes it on the following tick.
             */
            int32_t edge_offset_us =
                (int32_t)(last_edge_timestamp_us - acquisition->started_at_us);

            if ((edge_offset_us >= 0) &&
                ((uint32_t)edge_offset_us > config->first_edge_timeout_us))
            {
                acquisition->status = ROBOT_WHEEL_STARTUP_FAULT;
                return ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT;
            }

            acquisition->first_edge_at_us =
                (edge_offset_us < 0) ?
                acquisition->started_at_us : last_edge_timestamp_us;
            acquisition->status = ROBOT_WHEEL_STARTUP_WAIT_PERIOD;
        }
        else
        {
            elapsed_us = now_us - acquisition->started_at_us;
            if (elapsed_us > config->first_edge_timeout_us)
            {
                acquisition->status = ROBOT_WHEEL_STARTUP_FAULT;
                return ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT;
            }

            advance_startup_duty_ramp(acquisition, now_us);
            return ROBOT_WHEEL_STARTUP_OK;
        }
    }

    if (feedback_valid != 0U)
    {
        acquisition->status = ROBOT_WHEEL_STARTUP_READY;
        return ROBOT_WHEEL_STARTUP_OK;
    }

    elapsed_us = now_us - acquisition->first_edge_at_us;
    if (elapsed_us > config->pulse_period_timeout_us)
    {
        acquisition->status = ROBOT_WHEEL_STARTUP_FAULT;
        return ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT;
    }

    /*
     * A raw edge starts the period-validity window, but does not yet provide
     * a trustworthy speed. Keep ramping until the estimator supplies a valid
     * direction-qualified period or the absolute period timeout expires.
     */
    advance_startup_duty_ramp(acquisition, now_us);
    return ROBOT_WHEEL_STARTUP_OK;
}

void RobotWheelStartupAcquisition_Cancel(
    RobotWheelStartupAcquisition *acquisition)
{
    if (acquisition == NULL)
        return;

    acquisition->baseline_pulse_count = 0U;
    acquisition->started_at_us = 0U;
    acquisition->first_edge_at_us = 0U;
    acquisition->last_duty_step_at_us = 0U;
    acquisition->current_duty_permille = 0U;
    acquisition->status = ROBOT_WHEEL_STARTUP_IDLE;
}
