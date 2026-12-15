#include "robot_wheel_output_sequencer.h"

#include <limits.h>
#include <stddef.h>

void RobotWheelOutputSequencer_Init(RobotWheelOutputSequencer *sequencer)
{
    if (sequencer == NULL)
        return;

    sequencer->coast_started_us = 0U;
    sequencer->applied_direction = 0;
    sequencer->last_applied_direction = 0;
    sequencer->coast_timestamp_valid = 0U;
    sequencer->ever_applied = 0U;
}

RobotWheelOutputAction RobotWheelOutputSequencer_Step(
    const RobotWheelOutputSequencer *sequencer,
    int16_t requested_duty_permille,
    uint32_t now_us,
    uint32_t reversal_deadtime_us,
    uint8_t quiet_qualified,
    int16_t *out_command_permille)
{
    int8_t requested_direction;
    uint32_t elapsed_us;

    if ((sequencer == NULL) || (out_command_permille == NULL) ||
        (requested_duty_permille < -1000) ||
        (requested_duty_permille > 1000) ||
        (reversal_deadtime_us == 0U) ||
        (quiet_qualified > 1U) ||
        (reversal_deadtime_us > (uint32_t)INT32_MAX) ||
        ((sequencer->applied_direction != -1) &&
         (sequencer->applied_direction != 0) &&
         (sequencer->applied_direction != 1)))
        return ROBOT_WHEEL_OUTPUT_INVALID;

    *out_command_permille = 0;

    if (requested_duty_permille == 0)
    {
        return (sequencer->applied_direction != 0) ?
               ROBOT_WHEEL_OUTPUT_COAST : ROBOT_WHEEL_OUTPUT_HOLD;
    }

    requested_direction = (requested_duty_permille < 0) ? -1 : 1;

    if (sequencer->applied_direction == requested_direction)
    {
        *out_command_permille = requested_duty_permille;
        return ROBOT_WHEEL_OUTPUT_APPLY;
    }

    if (sequencer->applied_direction != 0)
        return ROBOT_WHEEL_OUTPUT_COAST;

    /* Initial energization and same-direction restart are not reversals. */
    if ((sequencer->ever_applied == 0U) ||
        (sequencer->last_applied_direction == requested_direction))
    {
        *out_command_permille = requested_duty_permille;
        return ROBOT_WHEEL_OUTPUT_APPLY;
    }

    if (sequencer->coast_timestamp_valid == 0U)
        return ROBOT_WHEEL_OUTPUT_INVALID;

    elapsed_us = now_us - sequencer->coast_started_us;
    if ((elapsed_us > (uint32_t)INT32_MAX) ||
        (elapsed_us < reversal_deadtime_us) ||
        (quiet_qualified == 0U))
        return ROBOT_WHEEL_OUTPUT_WAIT;

    *out_command_permille = requested_duty_permille;
    return ROBOT_WHEEL_OUTPUT_APPLY;
}

uint8_t RobotWheelOutputSequencer_ConfirmCoast(
    RobotWheelOutputSequencer *sequencer,
    uint32_t now_us)
{
    if (sequencer == NULL)
        return 0U;

    sequencer->applied_direction = 0;
    sequencer->coast_started_us = now_us;
    sequencer->coast_timestamp_valid = 1U;
    return 1U;
}

uint8_t RobotWheelOutputSequencer_ConfirmApplied(
    RobotWheelOutputSequencer *sequencer,
    int8_t applied_direction)
{
    if ((sequencer == NULL) ||
        ((applied_direction != -1) && (applied_direction != 1)) ||
        ((sequencer->applied_direction != 0) &&
         (sequencer->applied_direction != applied_direction)))
        return 0U;

    sequencer->applied_direction = applied_direction;
    sequencer->last_applied_direction = applied_direction;
    sequencer->ever_applied = 1U;
    sequencer->coast_timestamp_valid = 0U;
    return 1U;
}
