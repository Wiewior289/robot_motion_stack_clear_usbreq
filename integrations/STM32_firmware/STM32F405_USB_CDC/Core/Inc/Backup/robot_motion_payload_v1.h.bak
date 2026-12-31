#ifndef ROBOT_MOTION_PAYLOAD_V1_H
#define ROBOT_MOTION_PAYLOAD_V1_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ROBOT_MOTION_SCHEMA_VERSION         0x01U
#define ROBOT_MOTION_TYPE_IMU_BATCH          0x01U
#define ROBOT_MOTION_TYPE_MOTION_RESULT      0x02U
#define ROBOT_MOTION_HEADER_SIZE             12U
#define ROBOT_MOTION_MAX_MESSAGE_SIZE        2048U
#define ROBOT_MOTION_IMU_BATCH_HEADER_SIZE   32U
#define ROBOT_MOTION_RECORD_HEADER_SIZE      20U
#define ROBOT_MOTION_MAX_RECORDS             32U
#define ROBOT_MOTION_MAX_VALUES              16U
#define ROBOT_MOTION_MOTION_RESULT_BODY_SIZE 40U

#define ROBOT_MOTION_VALUE_FORMAT_F32_LE       0x01U
#define ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT  0x01U
#define ROBOT_MOTION_SAMPLE_FLAG_NONFINITE     0x02U
#define ROBOT_MOTION_RESULT_FLAG_DECISION_VALID 0x0001U
#define ROBOT_MOTION_RESULT_FLAG_LED_SCHEDULED  0x0002U

#define ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED 0x0001U
#define ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED     0x0002U
#define ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR       0x0003U
#define ROBOT_MOTION_SENSOR_ACCELEROMETER              0x0004U
#define ROBOT_MOTION_SENSOR_GYROSCOPE                  0x0005U
#define ROBOT_MOTION_SENSOR_MAGNETIC_FIELD_UNCALIBRATED 0x0006U
#define ROBOT_MOTION_SENSOR_MAGNETIC_FIELD             0x0007U
#define ROBOT_MOTION_SENSOR_ROTATION_VECTOR            0x0008U
#define ROBOT_MOTION_SENSOR_GRAVITY                    0x0009U
#define ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION        0x000AU
#define ROBOT_MOTION_SENSOR_PRESSURE                   0x000BU

#define ROBOT_MOTION_DETECTOR_BENCH_THRESHOLD_V1 0x0001U
#define ROBOT_MOTION_EVENT_NONE                  0x0000U
#define ROBOT_MOTION_EVENT_IMPACT                0x0001U
#define ROBOT_MOTION_EVENT_LIFT_Z                0x0002U
#define ROBOT_MOTION_LED_NONE                    0x00U
#define ROBOT_MOTION_LED_SINGLE_PULSE            0x01U
#define ROBOT_MOTION_LED_DOUBLE_PULSE            0x02U

typedef enum
{
    ROBOT_MOTION_STATUS_OK = 0,
    ROBOT_MOTION_STATUS_BAD_ARGUMENT,
    ROBOT_MOTION_STATUS_BAD_HEADER,
    ROBOT_MOTION_STATUS_BAD_LENGTH,
    ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION,
    ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE,
    ROBOT_MOTION_STATUS_BAD_RECORD,
    ROBOT_MOTION_STATUS_BAD_RESULT
} RobotMotionStatus;

typedef struct
{
    uint16_t sensor_id;
    uint32_t sample_sequence;
    uint64_t event_timestamp_ns;
    uint8_t accuracy;
    uint8_t value_format;
    uint8_t value_count;
    uint8_t sample_flags;
    uint8_t has_nonfinite_value;
    /* memcpy preserves the exact IEEE-754 binary32 bit pattern in each float. */
    float values[ROBOT_MOTION_MAX_VALUES];
} RobotMotionImuRecord;

typedef struct
{
    uint32_t message_id;
    uint32_t stream_id;
    uint64_t first_event_timestamp_ns;
    uint64_t last_event_timestamp_ns;
    uint16_t record_count;
    uint32_t ring_overwrite_total;
    uint32_t tx_queue_drop_total;
    RobotMotionImuRecord records[ROBOT_MOTION_MAX_RECORDS];
} RobotMotionImuBatch;

typedef struct
{
    uint32_t in_reply_to_message_id;
    uint32_t event_id;
    uint16_t detector_id;
    uint16_t event_type;
    uint16_t trigger_sensor_id;
    uint16_t result_flags;
    uint32_t trigger_sample_sequence;
    uint64_t trigger_event_timestamp_ns;
    uint32_t analysis_duration_us;
    uint16_t records_received;
    uint16_t records_used;
    uint16_t records_rejected;
    uint8_t led_action;
} RobotMotionResult;

/* Decoded output is valid only when ROBOT_MOTION_STATUS_OK is returned. */
RobotMotionStatus RobotMotion_DecodeImuBatch(const uint8_t *data,
                                             size_t length,
                                             RobotMotionImuBatch *out_batch);
RobotMotionStatus RobotMotion_EncodeImuBatch(const RobotMotionImuBatch *batch,
                                             uint8_t *out_data,
                                             size_t out_capacity,
                                             size_t *out_length);
RobotMotionStatus RobotMotion_DecodeMotionResult(const uint8_t *data,
                                                 size_t length,
                                                 uint32_t *out_message_id,
                                                 RobotMotionResult *out_result);
RobotMotionStatus RobotMotion_EncodeMotionResult(uint32_t message_id,
                                                 const RobotMotionResult *result,
                                                 uint8_t *out_data,
                                                 size_t out_capacity,
                                                 size_t *out_length);

#ifdef __cplusplus
}
#endif

#endif /* ROBOT_MOTION_PAYLOAD_V1_H */
