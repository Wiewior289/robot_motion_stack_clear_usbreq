#include "robot_peripheral_controller.h"

#include <string.h>

static uint8_t actuator_valid(uint8_t actuator_id)
{
    return ((actuator_id >= ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH) &&
            (actuator_id <= ROBOT_CONTROL_ACTUATOR_VACUUM)) ? 1U : 0U;
}

static uint8_t id_is_newer(uint32_t candidate, uint32_t previous)
{
    uint32_t delta = candidate - previous;
    return ((delta != 0U) && (delta < 0x80000000UL)) ? 1U : 0U;
}

static uint8_t output_state_valid(uint8_t state)
{
    return ((state == ROBOT_CONTROL_ACTUATOR_OFF) ||
            (state == ROBOT_CONTROL_ACTUATOR_ON)) ? 1U : 0U;
}

static RobotPeripheralResult refresh_output_state(
    RobotPeripheralController *controller, uint8_t actuator_id)
{
    uint8_t state = ROBOT_CONTROL_ACTUATOR_UNKNOWN;

    if ((controller->available[actuator_id] == 0U) ||
        (controller->ops->read_output(controller->ops_context,
                                      actuator_id, &state) == 0U) ||
        (output_state_valid(state) == 0U))
    {
        controller->output_state[actuator_id] = ROBOT_CONTROL_ACTUATOR_UNKNOWN;
        controller->fault_flags |= (1UL << actuator_id);
        return ROBOT_PERIPHERAL_IO_ERROR;
    }

    controller->output_state[actuator_id] = state;
    return ROBOT_PERIPHERAL_OK;
}

static RobotPeripheralResult write_and_verify(
    RobotPeripheralController *controller,
    uint8_t actuator_id,
    uint8_t requested_state)
{
    RobotPeripheralResult result;

    result = controller->ops->set_output(controller->ops_context,
                                          actuator_id, requested_state);
    if (result != ROBOT_PERIPHERAL_OK)
    {
        controller->output_state[actuator_id] = ROBOT_CONTROL_ACTUATOR_UNKNOWN;
        controller->fault_flags |= (1UL << actuator_id);
        return result;
    }

    result = refresh_output_state(controller, actuator_id);
    if (result != ROBOT_PERIPHERAL_OK)
        return result;

    if (controller->output_state[actuator_id] != requested_state)
    {
        controller->fault_flags |= (1UL << actuator_id);
        return ROBOT_PERIPHERAL_IO_ERROR;
    }

    return ROBOT_PERIPHERAL_OK;
}

static void fill_status(RobotPeripheralController *controller,
                        const RobotControlPeripheralCommand *command,
                        RobotControlPeripheralStatus *status,
                        uint8_t result)
{
    (void)memset(status, 0, sizeof(*status));
    status->in_reply_to_message_id = command->message_id;
    status->command_id = command->command_id;
    status->actuator_id = command->actuator_id;
    status->requested_state = command->requested_state;
    status->output_state = controller->output_state[command->actuator_id];
    status->result = result;
    status->fault_flags = controller->fault_flags;
}

static RobotPeripheralResult turn_off(
    RobotPeripheralController *controller, uint8_t actuator_id)
{
    RobotPeripheralResult result;

    controller->lease_duration_us[actuator_id] = 0U;
    if (controller->available[actuator_id] == 0U)
    {
        controller->output_state[actuator_id] = ROBOT_CONTROL_ACTUATOR_UNKNOWN;
        return ROBOT_PERIPHERAL_BAD_STATE;
    }

    result = write_and_verify(controller, actuator_id,
                              ROBOT_CONTROL_ACTUATOR_OFF);
    if (result != ROBOT_PERIPHERAL_OK)
        return result;

    return ROBOT_PERIPHERAL_OK;
}

static uint8_t map_result(RobotPeripheralResult result)
{
    switch (result)
    {
        case ROBOT_PERIPHERAL_OK:
            return ROBOT_CONTROL_PERIPHERAL_RESULT_ACCEPTED;
        case ROBOT_PERIPHERAL_BAD_RANGE:
            return ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_RANGE;
        case ROBOT_PERIPHERAL_INTERLOCK:
            return ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_INTERLOCK;
        case ROBOT_PERIPHERAL_BAD_STATE:
        case ROBOT_PERIPHERAL_STALE_COMMAND:
            return ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_BAD_STATE;
        case ROBOT_PERIPHERAL_IO_ERROR:
        default:
            return ROBOT_CONTROL_PERIPHERAL_RESULT_FAILED;
    }
}

uint8_t RobotPeripheralController_Init(
    RobotPeripheralController *controller,
    const RobotPeripheralOps *ops,
    void *ops_context,
    uint32_t max_lease_us)
{
    uint8_t actuator_id;

    if ((controller == NULL) || (ops == NULL) ||
        (ops->is_available == NULL) || (ops->interlocks_ok == NULL) ||
        (ops->set_output == NULL) || (ops->read_output == NULL) ||
        (max_lease_us == 0U) || (max_lease_us >= 0x80000000UL))
        return 0U;

    (void)memset(controller, 0, sizeof(*controller));
    controller->ops = ops;
    controller->ops_context = ops_context;
    controller->max_lease_us = max_lease_us;
    controller->initialized = 1U;

    for (actuator_id = ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH;
         actuator_id <= ROBOT_CONTROL_ACTUATOR_VACUUM;
         actuator_id++)
    {
        controller->output_state[actuator_id] = ROBOT_CONTROL_ACTUATOR_UNKNOWN;
        controller->available[actuator_id] =
            (ops->is_available(ops_context, actuator_id) != 0U) ? 1U : 0U;

        if (controller->available[actuator_id] != 0U)
        {
            if (write_and_verify(controller, actuator_id,
                                 ROBOT_CONTROL_ACTUATOR_OFF) != ROBOT_PERIPHERAL_OK)
                return 0U;
        }
    }

    return 1U;
}

void RobotPeripheralController_ResetSession(RobotPeripheralController *controller)
{
    uint8_t actuator_id;

    if ((controller == NULL) || (controller->initialized == 0U))
        return;

    for (actuator_id = ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH;
         actuator_id <= ROBOT_CONTROL_ACTUATOR_VACUUM;
         actuator_id++)
    {
        if (controller->available[actuator_id] != 0U)
            (void)turn_off(controller, actuator_id);
        controller->last_command_valid[actuator_id] = 0U;
        controller->last_command_id[actuator_id] = 0U;
        controller->last_command_state[actuator_id] = ROBOT_CONTROL_ACTUATOR_OFF;
        controller->last_command_lease_ms[actuator_id] = 0U;
        controller->last_command_result[actuator_id] =
            ROBOT_CONTROL_PERIPHERAL_RESULT_NONE;
        controller->lease_start_us[actuator_id] = 0U;
        controller->lease_duration_us[actuator_id] = 0U;
    }
}

RobotPeripheralResult RobotPeripheralController_Process(
    RobotPeripheralController *controller,
    const RobotControlPeripheralCommand *command,
    uint32_t now_us,
    uint8_t link_alive,
    RobotControlPeripheralStatus *out_status)
{
    uint8_t id;
    uint8_t result_code;
    RobotPeripheralResult result;

    if ((controller == NULL) || (controller->initialized == 0U) ||
        (command == NULL) || (out_status == NULL))
        return ROBOT_PERIPHERAL_BAD_ARGUMENT;

    id = command->actuator_id;
    if ((actuator_valid(id) == 0U) || (command->command_id == 0U) ||
        (command->requested_state > ROBOT_CONTROL_ACTUATOR_ON))
        return ROBOT_PERIPHERAL_BAD_ARGUMENT;

    (void)memset(out_status, 0, sizeof(*out_status));
    out_status->in_reply_to_message_id = command->message_id;
    out_status->command_id = command->command_id;
    out_status->actuator_id = id;
    out_status->requested_state = command->requested_state;
    out_status->output_state = controller->output_state[id];

    if (((command->requested_state == ROBOT_CONTROL_ACTUATOR_OFF) &&
         (command->valid_for_ms != 0U)) ||
        ((command->requested_state == ROBOT_CONTROL_ACTUATOR_ON) &&
         (command->valid_for_ms == 0U)))
    {
        result = ROBOT_PERIPHERAL_BAD_RANGE;
        result_code = map_result(result);
        out_status->result = result_code;
        out_status->fault_flags = controller->fault_flags;
        return result;
    }

    if (controller->last_command_valid[id] != 0U)
    {
        if (command->command_id == controller->last_command_id[id])
        {
            if ((command->requested_state != controller->last_command_state[id]) ||
                (command->valid_for_ms != controller->last_command_lease_ms[id]))
            {
                result = ROBOT_PERIPHERAL_STALE_COMMAND;
                result_code = map_result(result);
            }
            else
            {
                /* A duplicate reports the cached result but never renews its lease. */
                result = (controller->last_command_result[id] ==
                          ROBOT_CONTROL_PERIPHERAL_RESULT_ACCEPTED) ?
                         ROBOT_PERIPHERAL_OK : ROBOT_PERIPHERAL_BAD_STATE;
                result_code = controller->last_command_result[id];
            }
            (void)refresh_output_state(controller, id);
            out_status->output_state = controller->output_state[id];
            out_status->result = result_code;
            out_status->fault_flags = controller->fault_flags;
            return result;
        }

        if (id_is_newer(command->command_id,
                        controller->last_command_id[id]) == 0U)
        {
            result = ROBOT_PERIPHERAL_STALE_COMMAND;
            out_status->result = map_result(result);
            out_status->fault_flags = controller->fault_flags;
            return result;
        }
    }

    controller->last_command_valid[id] = 1U;
    controller->last_command_id[id] = command->command_id;
    controller->last_command_state[id] = command->requested_state;
    controller->last_command_lease_ms[id] = command->valid_for_ms;

    if (command->requested_state == ROBOT_CONTROL_ACTUATOR_OFF)
    {
        result = turn_off(controller, id);
    }
    else if (link_alive == 0U)
    {
        result = ROBOT_PERIPHERAL_INTERLOCK;
    }
    else if (controller->available[id] == 0U)
    {
        result = ROBOT_PERIPHERAL_BAD_STATE;
    }
    else if (controller->ops->interlocks_ok(
                 controller->ops_context, id) == 0U)
    {
        result = ROBOT_PERIPHERAL_INTERLOCK;
    }
    else if (((uint32_t)command->valid_for_ms * 1000UL) >
             controller->max_lease_us)
    {
        result = ROBOT_PERIPHERAL_BAD_RANGE;
    }
    else
    {
        result = write_and_verify(controller, id,
                                  ROBOT_CONTROL_ACTUATOR_ON);
        if (result == ROBOT_PERIPHERAL_OK)
        {
            controller->lease_start_us[id] = now_us;
            controller->lease_duration_us[id] =
                (uint32_t)command->valid_for_ms * 1000UL;
        }
    }

    if (result != ROBOT_PERIPHERAL_OK)
        controller->lease_duration_us[id] = 0U;

    result_code = map_result(result);
    controller->last_command_result[id] = result_code;
    out_status->output_state = controller->output_state[id];
    out_status->result = result_code;
    out_status->fault_flags = controller->fault_flags;
    return result;
}

void RobotPeripheralController_Step(
    RobotPeripheralController *controller,
    uint32_t now_us,
    uint8_t link_alive)
{
    uint8_t id;

    if ((controller == NULL) || (controller->initialized == 0U))
        return;

    for (id = ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH;
         id <= ROBOT_CONTROL_ACTUATOR_VACUUM;
         id++)
    {
        uint8_t interlocks_ok = 1U;
        uint8_t expired;

        if ((controller->available[id] == 0U) ||
            (controller->output_state[id] != ROBOT_CONTROL_ACTUATOR_ON))
            continue;

        interlocks_ok = controller->ops->interlocks_ok(
            controller->ops_context, id);
        expired = ((uint32_t)(now_us - controller->lease_start_us[id]) >=
                   controller->lease_duration_us[id]) ? 1U : 0U;

        if ((link_alive == 0U) || (expired != 0U) || (interlocks_ok == 0U))
            (void)turn_off(controller, id);
    }
}

uint8_t RobotPeripheralController_GetOutputState(
    const RobotPeripheralController *controller,
    uint8_t actuator_id)
{
    if ((controller == NULL) || (controller->initialized == 0U) ||
        (actuator_valid(actuator_id) == 0U))
        return ROBOT_CONTROL_ACTUATOR_UNKNOWN;
    return controller->output_state[actuator_id];
}

uint32_t RobotPeripheralController_GetFaultFlags(
    const RobotPeripheralController *controller)
{
    return (controller != NULL) ? controller->fault_flags : 0xFFFFFFFFUL;
}
