#include "robot_motion_config_v1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void putf(uint8_t *p, float f)
{
    uint32_t bits;
    (void)memcpy(&bits, &f, sizeof(bits));
    put32(p, bits);
}

static void make_header(uint8_t *p, uint8_t command)
{
    (void)memset(p, 0, ROBOT_MOTION_CONFIG_WIRE_SIZE);
    p[0] = ROBOT_MOTION_SCHEMA_VERSION;
    p[1] = ROBOT_MOTION_TYPE_CONFIG_COMMAND;
    put16(p + 4U, ROBOT_MOTION_CONFIG_BODY_SIZE);
    put32(p + 8U, 0x1234U);
    p[12U] = command;
}

static void fill_values(uint8_t *p,
                        float threshold_x,
                        float threshold_y,
                        float threshold_z,
                        float rearm_x,
                        float rearm_y,
                        float rearm_z)
{
    size_t offset = 18U;

    putf(p + offset, threshold_x); offset += 4U;
    putf(p + offset, threshold_y); offset += 4U;
    putf(p + offset, threshold_z); offset += 4U;
    putf(p + offset, rearm_x); offset += 4U;
    putf(p + offset, rearm_y); offset += 4U;
    putf(p + offset, rearm_z); offset += 4U;
    putf(p + offset, 11.0f); offset += 4U;
    putf(p + offset, 5.0f); offset += 4U;
    putf(p + offset, 30.0f); offset += 4U;
    put16(p + offset, 10U); offset += 2U;
    put16(p + offset, 2U); offset += 2U;
    put16(p + offset, 10U); offset += 2U;
    put16(p + offset, 250U);
}

static void test_defaults_and_validation(void)
{
    RobotMotionConfig config;

    RobotMotionConfig_Defaults(&config);
    assert(config.config_id == 1U);
    assert(config.axis_threshold_mps2[0] == 3.0f);
    assert(config.axis_threshold_mps2[2] == 4.0f);
    assert(config.baseline_window_samples == 10U);
    assert(RobotMotionConfig_Validate(&config) == 1U);

    config.axis_rearm_mps2[0] = config.axis_threshold_mps2[0];
    assert(RobotMotionConfig_Validate(&config) == 0U);
}

static void test_get_command(void)
{
    uint8_t payload[ROBOT_MOTION_CONFIG_WIRE_SIZE];
    RobotMotionConfigMessage message;

    make_header(payload, ROBOT_MOTION_CONFIG_CMD_GET);
    assert(RobotMotionConfig_DecodeCommand(payload, sizeof(payload), &message) ==
           ROBOT_MOTION_STATUS_OK);
    assert(message.command == ROBOT_MOTION_CONFIG_CMD_GET);
    assert(message.status == ROBOT_MOTION_CONFIG_STATUS_OK);
}

static void test_set_command_roundtrip(void)
{
    uint8_t payload[ROBOT_MOTION_CONFIG_WIRE_SIZE];
    uint8_t response[ROBOT_MOTION_CONFIG_WIRE_SIZE];
    RobotMotionConfigMessage message;
    size_t response_length = 0U;

    make_header(payload, ROBOT_MOTION_CONFIG_CMD_SET);
    put32(payload + 14U, 99U);
    fill_values(payload, 2.5f, 3.5f, 4.5f, 1.0f, 1.0f, 1.5f);

    assert(RobotMotionConfig_DecodeCommand(payload, sizeof(payload), &message) ==
           ROBOT_MOTION_STATUS_OK);
    assert(message.status == ROBOT_MOTION_CONFIG_STATUS_OK);
    assert(message.config.axis_threshold_mps2[1] == 3.5f);
    assert(message.config.cooldown_ms == 250U);

    assert(RobotMotionConfig_EncodeResponse(7U, message.command,
                                             ROBOT_MOTION_CONFIG_STATUS_OK,
                                             &message.config, response,
                                             sizeof(response), &response_length) ==
           ROBOT_MOTION_STATUS_OK);
    assert(response_length == ROBOT_MOTION_CONFIG_WIRE_SIZE);
    assert(response[1U] == ROBOT_MOTION_TYPE_CONFIG_RESPONSE);
    assert(response[12U] == ROBOT_MOTION_CONFIG_CMD_SET);
    assert(response[13U] == ROBOT_MOTION_CONFIG_STATUS_OK);
    assert(response[14U] == 99U);
}

static void test_reject_bad_threshold(void)
{
    uint8_t payload[ROBOT_MOTION_CONFIG_WIRE_SIZE];
    RobotMotionConfigMessage message;

    make_header(payload, ROBOT_MOTION_CONFIG_CMD_SET);
    fill_values(payload, 2.0f, 3.0f, 4.0f, 2.0f, 1.0f, 1.0f);
    assert(RobotMotionConfig_DecodeCommand(payload, sizeof(payload), &message) ==
           ROBOT_MOTION_STATUS_OK);
    assert(message.status == ROBOT_MOTION_CONFIG_STATUS_BAD_VALUE);
}

static void test_reject_nan(void)
{
    uint8_t payload[ROBOT_MOTION_CONFIG_WIRE_SIZE];
    RobotMotionConfigMessage message;

    make_header(payload, ROBOT_MOTION_CONFIG_CMD_SET);
    fill_values(payload, 2.0f, 3.0f, 4.0f, 1.0f, 1.0f, 1.0f);
    put32(payload + 18U + 12U, 0x7FC00000U); /* X rearm = quiet NaN. */
    assert(RobotMotionConfig_DecodeCommand(payload, sizeof(payload), &message) ==
           ROBOT_MOTION_STATUS_OK);
    assert(message.status == ROBOT_MOTION_CONFIG_STATUS_BAD_VALUE);
}

int main(void)
{
    test_defaults_and_validation();
    test_get_command();
    test_set_command_roundtrip();
    test_reject_bad_threshold();
    test_reject_nan();
    puts("ROBOT MOTION CONFIG V1 tests: PASS");
    return 0;
}
