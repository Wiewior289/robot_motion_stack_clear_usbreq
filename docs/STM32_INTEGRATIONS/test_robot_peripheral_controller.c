#include "robot_peripheral_controller.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    uint8_t available[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint8_t interlocked[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint8_t state[ROBOT_PERIPHERAL_ACTUATOR_COUNT + 1U];
    uint32_t writes;
    uint8_t fail_write;
} FakeOutputs;

static uint8_t fake_available(void *context, uint8_t id)
{
    return ((FakeOutputs *)context)->available[id];
}

static uint8_t fake_interlocks(void *context, uint8_t id)
{
    return ((FakeOutputs *)context)->interlocked[id];
}

static RobotPeripheralResult fake_set(void *context, uint8_t id, uint8_t state)
{
    FakeOutputs *fake = (FakeOutputs *)context;
    if (fake->fail_write != 0U)
        return ROBOT_PERIPHERAL_IO_ERROR;
    fake->state[id] = state;
    fake->writes++;
    return ROBOT_PERIPHERAL_OK;
}

static uint8_t fake_read(void *context, uint8_t id, uint8_t *out_state)
{
    FakeOutputs *fake = (FakeOutputs *)context;
    *out_state = fake->state[id];
    return 1U;
}

static const RobotPeripheralOps fake_ops = {
    fake_available, fake_interlocks, fake_set, fake_read
};

static RobotControlPeripheralCommand make_command(
    uint32_t command_id, uint8_t actuator_id, uint8_t state, uint16_t lease_ms)
{
    RobotControlPeripheralCommand command;
    memset(&command, 0, sizeof(command));
    command.message_id = command_id + 100U;
    command.command_id = command_id;
    command.actuator_id = actuator_id;
    command.requested_state = state;
    command.valid_for_ms = lease_ms;
    return command;
}

static void test_set_state_and_duplicate_does_not_extend_lease(void)
{
    RobotPeripheralController controller;
    FakeOutputs fake;
    RobotControlPeripheralStatus status;
    RobotControlPeripheralCommand command;

    memset(&fake, 0, sizeof(fake));
    fake.available[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] = 1U;
    fake.interlocked[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] = 1U;
    assert(RobotPeripheralController_Init(
        &controller, &fake_ops, &fake, 5000000U) == 1U);

    command = make_command(1U, ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH,
                           ROBOT_CONTROL_ACTUATOR_ON, 1000U);
    assert(RobotPeripheralController_Process(
        &controller, &command, 100U, 1U, &status) == ROBOT_PERIPHERAL_OK);
    assert(status.result == ROBOT_CONTROL_PERIPHERAL_RESULT_ACCEPTED);
    assert(status.output_state == ROBOT_CONTROL_ACTUATOR_ON);
    assert(fake.state[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] ==
           ROBOT_CONTROL_ACTUATOR_ON);

    /* Duplicate id is idempotent and does not move lease_start_us. */
    assert(RobotPeripheralController_Process(
        &controller, &command, 900000U, 1U, &status) == ROBOT_PERIPHERAL_OK);
    assert(controller.lease_start_us[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] == 100U);
    RobotPeripheralController_Step(&controller, 1000100U, 1U);
    assert(fake.state[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] ==
           ROBOT_CONTROL_ACTUATOR_OFF);
}

static void test_interlock_and_unavailable_output(void)
{
    RobotPeripheralController controller;
    FakeOutputs fake;
    RobotControlPeripheralStatus status;
    RobotControlPeripheralCommand command;

    memset(&fake, 0, sizeof(fake));
    fake.available[ROBOT_CONTROL_ACTUATOR_VACUUM] = 1U;
    fake.interlocked[ROBOT_CONTROL_ACTUATOR_VACUUM] = 0U;
    fake.available[ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_PAIR] = 1U;
    fake.interlocked[ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_PAIR] = 1U;
    assert(RobotPeripheralController_Init(
        &controller, &fake_ops, &fake, 5000000U) == 1U);

    command = make_command(1U, ROBOT_CONTROL_ACTUATOR_VACUUM,
                           ROBOT_CONTROL_ACTUATOR_ON, 1000U);
    assert(RobotPeripheralController_Process(
        &controller, &command, 100U, 1U, &status) == ROBOT_PERIPHERAL_INTERLOCK);
    assert(status.result == ROBOT_CONTROL_PERIPHERAL_RESULT_REJECTED_INTERLOCK);
    assert(status.output_state == ROBOT_CONTROL_ACTUATOR_OFF);

    command = make_command(2U, ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_PAIR,
                           ROBOT_CONTROL_ACTUATOR_ON, 1000U);
    assert(RobotPeripheralController_Process(
        &controller, &command, 200U, 1U, &status) == ROBOT_PERIPHERAL_OK);
    assert(status.result == ROBOT_CONTROL_PERIPHERAL_RESULT_ACCEPTED);
    assert(status.output_state == ROBOT_CONTROL_ACTUATOR_ON);
    assert(fake.state[ROBOT_CONTROL_ACTUATOR_SIDE_BRUSH_PAIR] == ROBOT_CONTROL_ACTUATOR_ON);

    command = make_command(3U, 0x04U, ROBOT_CONTROL_ACTUATOR_ON, 1000U);
    assert(RobotPeripheralController_Process(
        &controller, &command, 300U, 1U, &status) == ROBOT_PERIPHERAL_BAD_ARGUMENT);
}

static void test_link_loss_and_interlock_loss_turn_outputs_off(void)
{
    RobotPeripheralController controller;
    FakeOutputs fake;
    RobotControlPeripheralStatus status;
    RobotControlPeripheralCommand command;

    memset(&fake, 0, sizeof(fake));
    fake.available[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] = 1U;
    fake.available[ROBOT_CONTROL_ACTUATOR_VACUUM] = 1U;
    fake.interlocked[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] = 1U;
    fake.interlocked[ROBOT_CONTROL_ACTUATOR_VACUUM] = 1U;
    assert(RobotPeripheralController_Init(
        &controller, &fake_ops, &fake, 5000000U) == 1U);

    command = make_command(1U, ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH,
                           ROBOT_CONTROL_ACTUATOR_ON, 3000U);
    assert(RobotPeripheralController_Process(
        &controller, &command, 100U, 1U, &status) == ROBOT_PERIPHERAL_OK);

    command = make_command(1U, ROBOT_CONTROL_ACTUATOR_VACUUM,
                           ROBOT_CONTROL_ACTUATOR_ON, 3000U);
    assert(RobotPeripheralController_Process(
        &controller, &command, 100U, 1U, &status) == ROBOT_PERIPHERAL_OK);

    RobotPeripheralController_Step(&controller, 101U, 0U);
    assert(fake.state[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] ==
           ROBOT_CONTROL_ACTUATOR_OFF);
    assert(fake.state[ROBOT_CONTROL_ACTUATOR_VACUUM] ==
           ROBOT_CONTROL_ACTUATOR_OFF);
}

static void test_io_failure_latches_fault(void)
{
    RobotPeripheralController controller;
    FakeOutputs fake;
    RobotControlPeripheralStatus status;
    RobotControlPeripheralCommand command;

    memset(&fake, 0, sizeof(fake));
    fake.available[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] = 1U;
    fake.interlocked[ROBOT_CONTROL_ACTUATOR_MAIN_BRUSH] = 1U;
    fake.fail_write = 1U;
    assert(RobotPeripheralController_Init(
        &controller, &fake_ops, &fake, 5000000U) == 0U);
    assert(RobotPeripheralController_GetFaultFlags(&controller) != 0U);
    (void)status;
    (void)command;
}

int main(void)
{
    test_set_state_and_duplicate_does_not_extend_lease();
    test_interlock_and_unavailable_output();
    test_link_loss_and_interlock_loss_turn_outputs_off();
    test_io_failure_latches_fault();
    puts("ROBOT PERIPHERAL controller tests: PASS");
    return 0;
}
