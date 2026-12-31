#ifndef ROBOT_WHEEL_OUTPUT_SEQUENCER_H
#define ROBOT_WHEEL_OUTPUT_SEQUENCER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_WHEEL_OUTPUT_HOLD = 0U,
    ROBOT_WHEEL_OUTPUT_COAST,
    ROBOT_WHEEL_OUTPUT_WAIT,
    ROBOT_WHEEL_OUTPUT_APPLY,
    ROBOT_WHEEL_OUTPUT_INVALID
} RobotWheelOutputAction;

typedef struct
{
    uint32_t coast_started_us;
    int8_t applied_direction;
    uint8_t coast_timestamp_valid;
    uint8_t ever_applied;
} RobotWheelOutputSequencer;

/* Initial state is known coast, with no prior energized direction. */
void RobotWheelOutputSequencer_Init(RobotWheelOutputSequencer *sequencer);

/*
 * Plan one bounded output action. The function never waits or touches hardware.
 * Any nonzero request after a previously energized wheel is COASTed remains
 * WAIT until ConfirmCoast(), caller-supplied deadtime and external quiet
 * qualification are all satisfied. Same-direction duty changes while still
 * energized APPLY immediately; a confirmed COAST always rearms the wait.
 */
RobotWheelOutputAction RobotWheelOutputSequencer_Step(
    const RobotWheelOutputSequencer *sequencer,
    int16_t requested_duty_permille,
    uint32_t now_us,
    uint32_t reversal_deadtime_us,
    uint8_t quiet_qualified,
    int16_t *out_command_permille);

/* Call only after the hardware driver confirms that coast was applied. */
uint8_t RobotWheelOutputSequencer_ConfirmCoast(
    RobotWheelOutputSequencer *sequencer,
    uint32_t now_us);

/* Call only after the hardware driver confirms a nonzero signed command. */
uint8_t RobotWheelOutputSequencer_ConfirmApplied(
    RobotWheelOutputSequencer *sequencer,
    int8_t applied_direction);

#ifdef __cplusplus
}
#endif

#endif
