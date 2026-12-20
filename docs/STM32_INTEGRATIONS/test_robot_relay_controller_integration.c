#include "robot_motion_controller.h"
#include "robot_control_link_v1.h"
#include "robot_relay_permit_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    RobotMotionPlatformFeedback feedback;
    uint32_t stop_count;
    uint32_t apply_count;
} FakePlatform;

typedef struct
{
    uint8_t permit;
    uint32_t enable_count;
    uint32_t disable_count;
} FakeRelay;

static RobotMotionPlatformResult platform_read(void *context,
                                                RobotMotionPlatformFeedback *out)
{
    *out = ((FakePlatform *)context)->feedback;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult platform_apply(void *context,
                                                int32_t linear, int32_t angular)
{
    FakePlatform *p = (FakePlatform *)context;
    (void)linear;
    (void)angular;
    p->apply_count++;
    p->feedback.stopped = 0U;
    return ROBOT_MOTION_PLATFORM_OK;
}

static RobotMotionPlatformResult platform_stop(void *context)
{
    FakePlatform *p = (FakePlatform *)context;
    p->stop_count++;
    return ROBOT_MOTION_PLATFORM_OK;
}

static const RobotMotionPlatformOps platform_ops = {
    platform_read, platform_apply, platform_stop
};

static uint8_t relay_enable(void *context)
{
    FakeRelay *r = (FakeRelay *)context;
    r->permit = 1U;
    r->enable_count++;
    return 1U;
}

static void relay_disable(void *context)
{
    FakeRelay *r = (FakeRelay *)context;
    r->permit = 0U;
    r->disable_count++;
}

static const RobotRelayPermitOps relay_ops = { relay_enable, relay_disable };

static size_t encode_heartbeat(uint8_t *out, uint32_t message_id,
                               uint32_t counter)
{
    RobotControlHeartbeat h;
    size_t n = 0U;
    memset(&h, 0, sizeof(h));
    h.message_id = message_id;
    h.heartbeat_counter = counter;
    assert(RobotControlLinkV1_EncodeHeartbeat(
        &h, out, ROBOT_MOTION_MAX_MESSAGE_SIZE, &n) == ROBOT_MOTION_STATUS_OK);
    return n;
}

static size_t encode_motion(uint8_t *out, uint32_t message_id,
                            uint32_t command_id, uint8_t code,
                            uint16_t lease_ms)
{
    RobotControlMotionCommand c;
    size_t n = 0U;
    memset(&c, 0, sizeof(c));
    c.message_id = message_id;
    c.command_id = command_id;
    c.command_code = code;
    /* STOP payload contract requires both velocity fields and lease to be zero. */
    c.linear_velocity_mm_s =
        (code == ROBOT_CONTROL_COMMAND_STOP) ? 0 : 100;
    c.valid_for_ms = lease_ms;
    assert(RobotControlLinkV1_EncodeMotionCommand(
        &c, out, ROBOT_MOTION_MAX_MESSAGE_SIZE, &n) == ROBOT_MOTION_STATUS_OK);
    return n;
}

static void feed(RobotControlDispatcher *d, uint32_t now,
                 const uint8_t *payload, size_t length)
{
    uint8_t response[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t response_length = 0U;
    uint8_t handled = 0U;
    assert(RobotControlDispatcher_Process(
        d, 0x1234U, now, payload, length, 99U,
        response, sizeof(response), &response_length, &handled) ==
        ROBOT_MOTION_STATUS_OK);
    assert(handled == 1U && response_length > 0U);
}

static void setup(RobotMotionController *c, RobotControlDispatcher *d,
                  FakePlatform *p, FakeRelay *r,
                  RobotRelayPermitPolicy *policy)
{
    const RobotMotionControllerConfig config = {
        500000U, 500000U, 1000U, 500, 1500, 250, 200, 800, 1U
    };
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t n;

    memset(p, 0, sizeof(*p));
    memset(r, 0, sizeof(*r));
    p->feedback.feedback_valid = 1U;
    p->feedback.platform_ready = 1U;
    p->feedback.interlocks_ok = 1U;
    p->feedback.stopped = 1U;
    RobotControlDispatcher_Init(d);
    assert(RobotMotionController_Init(c, d, &platform_ops, p, &config) == 1U);
    policy->ops = &relay_ops;
    policy->context = r;

    n = encode_heartbeat(payload, 1U, 1U);
    feed(d, 1000U, payload, n);
    assert(RobotMotionController_Arm(c, 1000U) == 1U);
    assert(RobotRelayPermitPolicy_Apply(
        policy, ROBOT_RELAY_POLICY_ARM_ACCEPTED) == 1U);
    assert(r->permit == 1U);
}

static void test_p0_stop_keeps_permit(void)
{
    RobotMotionController c;
    RobotControlDispatcher d;
    FakePlatform p;
    FakeRelay r;
    RobotRelayPermitPolicy policy;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t n;

    setup(&c, &d, &p, &r, &policy);
    n = encode_motion(payload, 2U, 1U, ROBOT_CONTROL_COMMAND_SET_MOTION, 500U);
    feed(&d, 2000U, payload, n);
    RobotMotionController_Step(&c, 2000U);
    n = encode_motion(payload, 3U, 2U, ROBOT_CONTROL_COMMAND_STOP, 0U);
    feed(&d, 2100U, payload, n);
    RobotMotionController_Step(&c, 2100U);
    assert(p.stop_count == 1U);
    assert(RobotRelayPermitPolicy_Apply(&policy, ROBOT_RELAY_POLICY_STOP) == 1U);
    assert(r.permit == 1U && r.disable_count == 0U);
    p.feedback.stopped = 1U;
    RobotMotionController_Step(&c, 2200U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_STOPPED);
    assert(c.armed == 1U);
    assert(d.motion_controller_ready == 1U);
    assert(r.permit == 1U && r.disable_count == 0U);
}

static void test_watchdog_stop_keeps_permit(void)
{
    RobotMotionController c;
    RobotControlDispatcher d;
    FakePlatform p;
    FakeRelay r;
    RobotRelayPermitPolicy policy;

    setup(&c, &d, &p, &r, &policy);
    RobotMotionController_Step(&c, 501001U);
    assert(p.stop_count == 1U);
    assert(RobotRelayPermitPolicy_Apply(
        &policy, ROBOT_RELAY_POLICY_LINK_WATCHDOG) == 1U);
    assert(r.permit == 1U && r.disable_count == 0U);
    p.feedback.stopped = 1U;
    RobotMotionController_Step(&c, 501100U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(c.armed == 0U);
    assert(r.permit == 1U);
}

static void test_lease_expiry_keeps_armed_and_permit(void)
{
    RobotMotionController c;
    RobotControlDispatcher d;
    FakePlatform p;
    FakeRelay r;
    RobotRelayPermitPolicy policy;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t n;

    setup(&c, &d, &p, &r, &policy);
    n = encode_motion(payload, 2U, 1U, ROBOT_CONTROL_COMMAND_SET_MOTION, 100U);
    feed(&d, 2000U, payload, n);
    RobotMotionController_Step(&c, 2000U);
    RobotMotionController_Step(&c, 102001U);
    assert(p.stop_count == 1U);
    assert(RobotRelayPermitPolicy_Apply(
        &policy, ROBOT_RELAY_POLICY_COMMAND_LEASE_EXPIRED) == 1U);
    p.feedback.stopped = 1U;
    RobotMotionController_Step(&c, 102100U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_STOPPED);
    assert(c.armed == 1U);
    assert(d.motion_controller_ready == 1U);
    assert(r.permit == 1U && r.disable_count == 0U);
}

static void test_scheduler_overrun_keeps_permit_but_fault_disables(void)
{
    RobotMotionController c;
    RobotControlDispatcher d;
    FakePlatform p;
    FakeRelay r;
    RobotRelayPermitPolicy policy;

    setup(&c, &d, &p, &r, &policy);
    RobotMotionController_Disarm(&c, 2000U);
    assert(RobotRelayPermitPolicy_Apply(
        &policy, ROBOT_RELAY_POLICY_SCHEDULER_OVERRUN) == 1U);
    assert(r.permit == 1U && r.disable_count == 0U);

    /* Missing stop confirmation past the configured timeout latches FAULT. */
    p.feedback.stopped = 0U;
    RobotMotionController_Step(&c, 1002001U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_FAULT);
    assert(RobotRelayPermitPolicy_Apply(&policy, ROBOT_RELAY_POLICY_FAULT) == 1U);
    assert(r.permit == 0U && r.disable_count == 1U);
}


static void test_session_rollover_requests_local_stop_and_keeps_permit(void)
{
    RobotMotionController c;
    RobotControlDispatcher d;
    FakePlatform p;
    FakeRelay r;
    RobotRelayPermitPolicy policy;
    uint8_t payload[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    uint8_t response[ROBOT_MOTION_MAX_MESSAGE_SIZE];
    size_t n, response_length = 0U;
    uint8_t handled = 0U;

    setup(&c, &d, &p, &r, &policy);
    n = encode_motion(payload, 2U, 1U, ROBOT_CONTROL_COMMAND_SET_MOTION, 500U);
    feed(&d, 2000U, payload, n);
    RobotMotionController_Step(&c, 2000U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_MOVING);

    n = encode_heartbeat(payload, 3U, 1U);
    assert(RobotControlDispatcher_Process(
        &d, 0x5678U, 3000U, payload, n, 4U,
        response, sizeof(response), &response_length, &handled) ==
        ROBOT_MOTION_STATUS_OK);
    assert(handled == 1U);
    assert(d.motion_controller_ready == 0U);
    assert(d.session_change_pending == 1U);
    assert(RobotMotionController_Arm(&c, 3001U) == 0U);

    assert(RobotControlDispatcher_TakeSessionChange(&d) == 1U);
    RobotMotionController_StopForSessionChange(&c, 3100U);
    RobotMotionController_Step(&c, 3100U);
    assert(p.stop_count == 1U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_STOPPING);
    assert(c.armed == 0U);
    assert(d.motion_controller_ready == 0U);
    assert(r.permit == 1U && r.disable_count == 0U);

    p.feedback.stopped = 1U;
    RobotMotionController_Step(&c, 3200U);
    assert(RobotMotionController_GetState(&c) == ROBOT_MOTION_CONTROLLER_SAFE_STANDBY);
    assert(r.permit == 1U && r.disable_count == 0U);
}

int main(void)
{
    test_p0_stop_keeps_permit();
    test_watchdog_stop_keeps_permit();
    test_lease_expiry_keeps_armed_and_permit();
    test_scheduler_overrun_keeps_permit_but_fault_disables();
    test_session_rollover_requests_local_stop_and_keeps_permit();
    puts("ROBOT RELAY CONTROLLER INTEGRATION tests: PASS");
    return 0;
}
