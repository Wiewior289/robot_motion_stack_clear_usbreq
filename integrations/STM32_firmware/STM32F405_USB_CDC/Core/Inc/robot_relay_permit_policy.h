#ifndef ROBOT_RELAY_PERMIT_POLICY_H
#define ROBOT_RELAY_PERMIT_POLICY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    ROBOT_RELAY_POLICY_ARM_ACCEPTED = 0U,
    ROBOT_RELAY_POLICY_DISARM,
    ROBOT_RELAY_POLICY_FAULT,
    ROBOT_RELAY_POLICY_STOP,
    ROBOT_RELAY_POLICY_LINK_WATCHDOG,
    ROBOT_RELAY_POLICY_COMMAND_LEASE_EXPIRED,
    ROBOT_RELAY_POLICY_SCHEDULER_OVERRUN,
    ROBOT_RELAY_POLICY_ARM_REJECTED
} RobotRelayPermitEvent;

typedef enum
{
    ROBOT_RELAY_POLICY_KEEP = 0U,
    ROBOT_RELAY_POLICY_ENABLE,
    ROBOT_RELAY_POLICY_DISABLE
} RobotRelayPermitAction;

typedef struct
{
    uint8_t (*enable)(void *context);
    void (*disable)(void *context);
} RobotRelayPermitOps;

typedef struct
{
    const RobotRelayPermitOps *ops;
    void *context;
} RobotRelayPermitPolicy;

/* Pure decision function, shared by firmware glue and host tests. */
RobotRelayPermitAction RobotRelayPermitPolicy_GetAction(
    RobotRelayPermitEvent event);

/* Applies the shared decision through injected hardware operations. */
uint8_t RobotRelayPermitPolicy_Apply(
    const RobotRelayPermitPolicy *policy,
    RobotRelayPermitEvent event);

#ifdef __cplusplus
}
#endif

#endif
