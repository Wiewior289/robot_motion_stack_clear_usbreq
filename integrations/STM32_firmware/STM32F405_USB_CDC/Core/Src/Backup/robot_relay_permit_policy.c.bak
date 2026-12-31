#include "robot_relay_permit_policy.h"

RobotRelayPermitAction RobotRelayPermitPolicy_GetAction(
    RobotRelayPermitEvent event)
{
    switch (event)
    {
        case ROBOT_RELAY_POLICY_ARM_ACCEPTED:
            return ROBOT_RELAY_POLICY_ENABLE;

        case ROBOT_RELAY_POLICY_DISARM:
        case ROBOT_RELAY_POLICY_FAULT:
            return ROBOT_RELAY_POLICY_DISABLE;

        case ROBOT_RELAY_POLICY_STOP:
        case ROBOT_RELAY_POLICY_LINK_WATCHDOG:
        case ROBOT_RELAY_POLICY_COMMAND_LEASE_EXPIRED:
        case ROBOT_RELAY_POLICY_SCHEDULER_OVERRUN:
        case ROBOT_RELAY_POLICY_ARM_REJECTED:
        default:
            return ROBOT_RELAY_POLICY_KEEP;
    }
}

uint8_t RobotRelayPermitPolicy_Apply(
    const RobotRelayPermitPolicy *policy,
    RobotRelayPermitEvent event)
{
    RobotRelayPermitAction action;

    if ((policy == 0) || (policy->ops == 0))
        return 0U;

    action = RobotRelayPermitPolicy_GetAction(event);
    if (action == ROBOT_RELAY_POLICY_ENABLE)
    {
        if (policy->ops->enable == 0)
            return 0U;
        return policy->ops->enable(policy->context);
    }
    else if (action == ROBOT_RELAY_POLICY_DISABLE)
    {
        if (policy->ops->disable == 0)
            return 0U;
        policy->ops->disable(policy->context);
    }

    return 1U;
}
