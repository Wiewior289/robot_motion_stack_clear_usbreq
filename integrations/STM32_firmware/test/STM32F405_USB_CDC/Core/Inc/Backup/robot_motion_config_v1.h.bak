#ifndef ROBOT_MOTION_CONFIG_V1_H
#define ROBOT_MOTION_CONFIG_V1_H

#include <stddef.h>
#include <stdint.h>
#include "robot_motion_payload_v1.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_MOTION_TYPE_CONFIG_COMMAND 0x30U
#define ROBOT_MOTION_TYPE_CONFIG_RESPONSE 0x31U
#define ROBOT_MOTION_CONFIG_BODY_SIZE 50U
#define ROBOT_MOTION_CONFIG_WIRE_SIZE (ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_CONFIG_BODY_SIZE)

#define ROBOT_MOTION_CONFIG_CMD_SET 0x01U
#define ROBOT_MOTION_CONFIG_CMD_GET 0x02U
#define ROBOT_MOTION_CONFIG_STATUS_OK 0x00U
#define ROBOT_MOTION_CONFIG_STATUS_BAD_COMMAND 0x01U
#define ROBOT_MOTION_CONFIG_STATUS_BAD_VALUE 0x02U
#define ROBOT_MOTION_CONFIG_STATUS_BAD_LENGTH 0x03U

typedef struct
{
    uint32_t config_id;
    float axis_threshold_mps2[3];
    float axis_rearm_mps2[3];
    float impact_threshold_mps2;
    float impact_rearm_mps2;
    float tilt_threshold_deg;
    uint16_t baseline_window_samples;
    uint16_t trigger_samples;
    uint16_t rearm_samples;
    uint16_t cooldown_ms;
} RobotMotionConfig;

typedef struct
{
    uint8_t command;
    uint8_t status;
    RobotMotionConfig config;
} RobotMotionConfigMessage;

void RobotMotionConfig_Defaults(RobotMotionConfig *config);
uint8_t RobotMotionConfig_Validate(const RobotMotionConfig *config);
RobotMotionStatus RobotMotionConfig_DecodeCommand(const uint8_t *data,
                                                   size_t length,
                                                   RobotMotionConfigMessage *out);
RobotMotionStatus RobotMotionConfig_EncodeResponse(uint32_t message_id,
                                                    uint8_t command,
                                                    uint8_t status,
                                                    const RobotMotionConfig *config,
                                                    uint8_t *out_data,
                                                    size_t out_capacity,
                                                    size_t *out_length);

#ifdef __cplusplus
}
#endif
#endif
