#include "robot_relay_permit_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    uint32_t enable_count;
    uint32_t disable_count;
} FakeRelay;

static uint8_t fake_enable(void *context)
{
    FakeRelay *relay = (FakeRelay *)context;
    relay->enable_count++;
    return 1U;
}

static void fake_disable(void *context)
{
    FakeRelay *relay = (FakeRelay *)context;
    relay->disable_count++;
}

static const RobotRelayPermitOps fake_ops = {
    fake_enable,
    fake_disable
};

static void test_policy_event_mapping(void)
{
    assert(RobotRelayPermitPolicy_GetAction(ROBOT_RELAY_POLICY_ARM_ACCEPTED) ==
           ROBOT_RELAY_POLICY_ENABLE);
    assert(RobotRelayPermitPolicy_GetAction(ROBOT_RELAY_POLICY_DISARM) ==
           ROBOT_RELAY_POLICY_DISABLE);
    assert(RobotRelayPermitPolicy_GetAction(ROBOT_RELAY_POLICY_FAULT) ==
           ROBOT_RELAY_POLICY_DISABLE);

    assert(RobotRelayPermitPolicy_GetAction(ROBOT_RELAY_POLICY_STOP) ==
           ROBOT_RELAY_POLICY_KEEP);
    assert(RobotRelayPermitPolicy_GetAction(ROBOT_RELAY_POLICY_LINK_WATCHDOG) ==
           ROBOT_RELAY_POLICY_KEEP);
    assert(RobotRelayPermitPolicy_GetAction(
               ROBOT_RELAY_POLICY_COMMAND_LEASE_EXPIRED) ==
           ROBOT_RELAY_POLICY_KEEP);
    assert(RobotRelayPermitPolicy_GetAction(
               ROBOT_RELAY_POLICY_SCHEDULER_OVERRUN) ==
           ROBOT_RELAY_POLICY_KEEP);
    assert(RobotRelayPermitPolicy_GetAction(ROBOT_RELAY_POLICY_ARM_REJECTED) ==
           ROBOT_RELAY_POLICY_KEEP);
}

static void test_apply_uses_injected_operations(void)
{
    FakeRelay fake;
    RobotRelayPermitPolicy policy;

    (void)memset(&fake, 0, sizeof(fake));
    policy.ops = &fake_ops;
    policy.context = &fake;

    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_ARM_ACCEPTED) == 1U);
    assert(fake.enable_count == 1U && fake.disable_count == 0U);

    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_STOP) == 1U);
    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_LINK_WATCHDOG) == 1U);
    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_COMMAND_LEASE_EXPIRED) == 1U);
    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_SCHEDULER_OVERRUN) == 1U);
    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_ARM_REJECTED) == 1U);
    assert(fake.enable_count == 1U && fake.disable_count == 0U);

    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_FAULT) == 1U);
    assert(fake.enable_count == 1U && fake.disable_count == 1U);

    assert(RobotRelayPermitPolicy_Apply(
               &policy, ROBOT_RELAY_POLICY_DISARM) == 1U);
    assert(fake.enable_count == 1U && fake.disable_count == 2U);
}

static void test_invalid_policy_fails(void)
{
    assert(RobotRelayPermitPolicy_Apply(0, ROBOT_RELAY_POLICY_FAULT) == 0U);
}

int main(void)
{
    test_policy_event_mapping();
    test_apply_uses_injected_operations();
    test_invalid_policy_fails();
    puts("ROBOT RELAY PERMIT POLICY tests: PASS");
    return 0;
}
