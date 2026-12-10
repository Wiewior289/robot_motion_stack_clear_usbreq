#include "robot_motion_payload_v1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t imu_batch_golden[88] = {
    0x01,0x01,0x00,0x00,0x4C,0x00,0x00,0x00,0x04,0x03,0x02,0x01,
    0x88,0x77,0x66,0x55,0x08,0x07,0x06,0x05,0x04,0x03,0x02,0x01,
    0x08,0x07,0x06,0x05,0x04,0x03,0x02,0x01,0x01,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x2C,0x00,0x01,0x00,
    0x44,0x33,0x22,0x11,0x08,0x07,0x06,0x05,0x04,0x03,0x02,0x01,
    0x03,0x01,0x06,0x01,0x00,0x00,0x80,0x3F,0x00,0x00,0x00,0xC0,
    0x00,0x00,0x00,0x3F,0xCD,0xCC,0xCC,0x3D,0xCD,0xCC,0x4C,0xBE,
    0x9A,0x99,0x99,0x3E
};

static const uint8_t motion_result_golden[52] = {
    0x01,0x02,0x00,0x00,0x28,0x00,0x00,0x00,0xD4,0xC3,0xB2,0xA1,
    0x04,0x03,0x02,0x01,0x07,0x00,0x00,0x00,0x01,0x00,0x01,0x00,
    0x01,0x00,0x03,0x00,0x44,0x33,0x22,0x11,0x08,0x07,0x06,0x05,
    0x04,0x03,0x02,0x01,0x7D,0x00,0x00,0x00,0x01,0x00,0x01,0x00,
    0x00,0x00,0x01,0x00
};

static uint32_t float_to_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put_u64(uint8_t *p, uint64_t v)
{
    put_u32(p, (uint32_t)v);
    put_u32(p + 4U, (uint32_t)(v >> 32));
}

static void test_golden_imu_batch(void)
{
    RobotMotionImuBatch batch;

    assert(RobotMotion_DecodeImuBatch(imu_batch_golden, sizeof(imu_batch_golden),
                                      &batch) == ROBOT_MOTION_STATUS_OK);
    assert(batch.message_id == 0x01020304UL);
    assert(batch.stream_id == 0x55667788UL);
    assert(batch.record_count == 1U);
    assert(batch.records[0].sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED);
    assert(batch.records[0].sample_sequence == 0x11223344UL);
    assert(batch.records[0].value_count == 6U);
    assert(float_to_bits(batch.records[0].values[0]) == 0x3F800000UL);
    assert(float_to_bits(batch.records[0].values[1]) == 0xC0000000UL);
    assert(batch.records[0].values[0] == 1.0f);
    assert(batch.records[0].values[1] == -2.0f);
    assert(batch.records[0].values[2] == 0.5f);
    assert(batch.records[0].values[3] > 0.099f &&
           batch.records[0].values[3] < 0.101f);
}

static void test_golden_imu_batch_roundtrip(void)
{
    RobotMotionImuBatch batch;
    uint8_t encoded[sizeof(imu_batch_golden)];
    size_t encoded_len = 0U;

    assert(RobotMotion_DecodeImuBatch(imu_batch_golden, sizeof(imu_batch_golden),
                                      &batch) == ROBOT_MOTION_STATUS_OK);
    assert(RobotMotion_EncodeImuBatch(&batch, encoded, sizeof(encoded),
                                      &encoded_len) == ROBOT_MOTION_STATUS_OK);
    assert(encoded_len == sizeof(imu_batch_golden));
    assert(memcmp(encoded, imu_batch_golden, sizeof(encoded)) == 0);
}

static void test_golden_motion_result(void)
{
    RobotMotionResult result;
    uint32_t message_id = 0U;
    uint8_t encoded[sizeof(motion_result_golden)];
    size_t encoded_len = 0U;

    assert(RobotMotion_DecodeMotionResult(motion_result_golden,
                                          sizeof(motion_result_golden),
                                          &message_id, &result) == ROBOT_MOTION_STATUS_OK);
    assert(message_id == 0xA1B2C3D4UL);
    assert(result.in_reply_to_message_id == 0x01020304UL);
    assert(result.event_id == 7U && result.event_type == ROBOT_MOTION_EVENT_IMPACT);
    assert(result.trigger_sensor_id == ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED);
    assert(result.trigger_sample_sequence == 0x11223344UL);
    assert(result.trigger_event_timestamp_ns == 0x0102030405060708ULL);
    assert(result.analysis_duration_us == 125U);

    assert(RobotMotion_EncodeMotionResult(message_id, &result, encoded,
                                          sizeof(encoded), &encoded_len) == ROBOT_MOTION_STATUS_OK);
    assert(encoded_len == sizeof(motion_result_golden));
    assert(memcmp(encoded, motion_result_golden, sizeof(encoded)) == 0);
}

static void expect_bad_batch(const uint8_t *data, size_t length)
{
    RobotMotionImuBatch batch;
    assert(RobotMotion_DecodeImuBatch(data, length, &batch) != ROBOT_MOTION_STATUS_OK);
}

static void test_common_header_rejections(void)
{
    uint8_t b[sizeof(imu_batch_golden)];

    memcpy(b, imu_batch_golden, sizeof(b));
    expect_bad_batch(b, 11U);
    memcpy(b, imu_batch_golden, sizeof(b));
    b[0] = 2U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[2] = 1U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[6] = 1U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[1] = ROBOT_MOTION_TYPE_MOTION_RESULT;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 4U, 75U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    expect_bad_batch(b, sizeof(b) - 1U);
    {
        uint8_t oversized[ROBOT_MOTION_MAX_MESSAGE_SIZE + 1U] = {0};
        oversized[0] = ROBOT_MOTION_SCHEMA_VERSION;
        oversized[1] = ROBOT_MOTION_TYPE_IMU_BATCH;
        expect_bad_batch(oversized, sizeof(oversized));
    }
}

static void test_batch_header_rejections(void)
{
    uint8_t b[sizeof(imu_batch_golden)];

    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 32U, 0U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 32U, 33U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 34U, 1U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u64(b + 16U, 9U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u64(b + 24U, 9U);
    expect_bad_batch(b, sizeof(b));
}

static void test_record_rejections(void)
{
    uint8_t b[sizeof(imu_batch_golden)];
    const size_t r = 44U;

    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + r, 19U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + r, 45U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 17U] = 0x7FU;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 18U] = 0U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 18U] = 17U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 19U] |= 0x80U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 18U] = 5U;
    put_u16(b + r, 40U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 16U] = 4U;
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 19U] = 0U;
    expect_bad_batch(b, sizeof(b)); /* Known uncalibrated sensor requires bias flag. */
    memcpy(b, imu_batch_golden, sizeof(b));
    b[r + 19U] = ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT;
    b[r + 20U] = 0x00U;
    b[r + 21U] = 0x00U;
    b[r + 22U] = 0x80U;
    b[r + 23U] = 0x7FU;
    expect_bad_batch(b, sizeof(b)); /* Non-finite flag is missing. */
}

static void test_unknown_sensor_and_nonfinite(void)
{
    uint8_t b[sizeof(imu_batch_golden)];
    RobotMotionImuBatch batch;

    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 46U, 0x7777U);
    assert(RobotMotion_DecodeImuBatch(b, sizeof(b), &batch) == ROBOT_MOTION_STATUS_OK);
    assert(batch.records[0].sensor_id == 0x7777U);
    assert(batch.records[0].sample_flags == ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT);

    memcpy(b, imu_batch_golden, sizeof(b));
    b[63U] = ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT |
             ROBOT_MOTION_SAMPLE_FLAG_NONFINITE;
    b[67U] = 0x7FU; /* First float becomes +infinity: 00 00 80 7F. */
    assert(RobotMotion_DecodeImuBatch(b, sizeof(b), &batch) == ROBOT_MOTION_STATUS_OK);
    assert(batch.records[0].has_nonfinite_value == 1U);
    assert(float_to_bits(batch.records[0].values[0]) == 0x7F800000UL);
    {
        uint8_t encoded[sizeof(b)];
        size_t encoded_len = 0U;
        assert(RobotMotion_EncodeImuBatch(&batch, encoded, sizeof(encoded),
                                          &encoded_len) == ROBOT_MOTION_STATUS_OK);
        assert(encoded_len == sizeof(b));
        assert(memcmp(encoded, b, sizeof(b)) == 0);
    }
}

static void test_unknown_sensor_with_generic_record_shape(void)
{
    uint8_t b[72];
    RobotMotionImuBatch batch;

    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 4U, 60U);
    put_u16(b + 44U, 28U);
    put_u16(b + 46U, 0x7F01U);
    b[61U] = ROBOT_MOTION_VALUE_FORMAT_F32_LE;
    b[62U] = 2U;
    b[63U] = ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT;
    assert(RobotMotion_DecodeImuBatch(b, sizeof(b), &batch) == ROBOT_MOTION_STATUS_OK);
    assert(batch.records[0].sensor_id == 0x7F01U);
    assert(batch.records[0].value_count == 2U);
    assert(batch.records[0].sample_flags == ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT);
}

static void test_two_record_order_and_boundaries(void)
{
    uint8_t b[132];
    RobotMotionImuBatch batch;

    memcpy(b, imu_batch_golden, sizeof(imu_batch_golden));
    memcpy(b + 88U, imu_batch_golden + 44U, 44U);
    put_u16(b + 4U, 120U);
    put_u16(b + 32U, 2U);
    put_u64(b + 24U, 0x0102030405060709ULL);
    put_u64(b + 88U + 8U, 0x0102030405060709ULL);
    assert(RobotMotion_DecodeImuBatch(b, sizeof(b), &batch) == ROBOT_MOTION_STATUS_OK);
    assert(batch.record_count == 2U);

    put_u64(b + 88U + 8U, 0x0102030405060707ULL);
    put_u64(b + 24U, 0x0102030405060707ULL);
    expect_bad_batch(b, sizeof(b));
}

static void test_short_batch_body_and_truncated_record_header(void)
{
    uint8_t b[44];

    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 4U, 32U);
    expect_bad_batch(b, sizeof(b));
    put_u16(b + 4U, 31U);
    expect_bad_batch(b, 43U);
}

static void test_truncated_record_and_trailing_body(void)
{
    uint8_t b[sizeof(imu_batch_golden)];

    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 44U, 100U);
    expect_bad_batch(b, sizeof(b));
    memcpy(b, imu_batch_golden, sizeof(b));
    put_u16(b + 4U, 77U);
    expect_bad_batch(b, sizeof(b));
}

static void test_motion_result_negative(void)
{
    uint8_t b[sizeof(motion_result_golden)];
    RobotMotionResult result;
    uint32_t message_id;

    memcpy(b, motion_result_golden, sizeof(b));
    b[51] = 1U;
    assert(RobotMotion_DecodeMotionResult(b, sizeof(b), &message_id, &result) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);
    memcpy(b, motion_result_golden, sizeof(b));
    put_u16(b + 26U, 0x8003U);
    assert(RobotMotion_DecodeMotionResult(b, sizeof(b), &message_id, &result) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);
    memcpy(b, motion_result_golden, sizeof(b));
    put_u16(b + 46U, 0U);
    assert(RobotMotion_DecodeMotionResult(b, sizeof(b), &message_id, &result) ==
           ROBOT_MOTION_STATUS_BAD_RESULT);
}

int main(void)
{
    test_golden_imu_batch();
    test_golden_imu_batch_roundtrip();
    test_golden_motion_result();
    test_common_header_rejections();
    test_batch_header_rejections();
    test_record_rejections();
    test_unknown_sensor_and_nonfinite();
    test_unknown_sensor_with_generic_record_shape();
    test_two_record_order_and_boundaries();
    test_short_batch_body_and_truncated_record_header();
    test_truncated_record_and_trailing_body();
    test_motion_result_negative();
    puts("ROBOT MOTION payload V1 codec tests: PASS");
    return 0;
}
