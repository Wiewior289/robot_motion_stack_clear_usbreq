#include "robot_motion_detector_v2.h"
#include "robot_motion_window_classifier.h"
#include "robot_motion_signal_preprocessor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void make_accel(RobotMotionImuRecord *r,
                       uint32_t sequence,
                       uint64_t timestamp_ns,
                       float x, float y, float z)
{
    (void)memset(r, 0, sizeof(*r));
    r->sensor_id = ROBOT_MOTION_SENSOR_ACCELEROMETER_UNCALIBRATED;
    r->sample_sequence = sequence;
    r->event_timestamp_ns = timestamp_ns;
    r->value_format = ROBOT_MOTION_VALUE_FORMAT_F32_LE;
    r->value_count = 6U;
    r->sample_flags = ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT;
    r->values[0] = x; r->values[1] = y; r->values[2] = z;
    r->values[3] = 0.0f; r->values[4] = 0.0f; r->values[5] = 0.0f;
}

static void make_linear(RobotMotionImuRecord *r,
                        uint32_t sequence,
                        uint64_t timestamp_ns,
                        float x, float y, float z)
{
    (void)memset(r, 0, sizeof(*r));
    r->sensor_id = ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION;
    r->sample_sequence = sequence;
    r->event_timestamp_ns = timestamp_ns;
    r->value_format = ROBOT_MOTION_VALUE_FORMAT_F32_LE;
    r->value_count = 3U;
    r->values[0] = x; r->values[1] = y; r->values[2] = z;
}

static void make_gravity(RobotMotionImuRecord *r,
                         uint32_t sequence,
                         uint64_t timestamp_ns,
                         float x, float y, float z)
{
    (void)memset(r, 0, sizeof(*r));
    r->sensor_id = ROBOT_MOTION_SENSOR_GRAVITY;
    r->sample_sequence = sequence;
    r->event_timestamp_ns = timestamp_ns;
    r->value_format = ROBOT_MOTION_VALUE_FORMAT_F32_LE;
    r->value_count = 3U;
    r->values[0] = x; r->values[1] = y; r->values[2] = z;
}


static void make_gyro(RobotMotionImuRecord *r,
                      uint32_t sequence,
                      uint64_t timestamp_ns,
                      float x, float y, float z,
                      float bx, float by, float bz)
{
    (void)memset(r, 0, sizeof(*r));
    r->sensor_id = ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED;
    r->sample_sequence = sequence;
    r->event_timestamp_ns = timestamp_ns;
    r->value_format = ROBOT_MOTION_VALUE_FORMAT_F32_LE;
    r->value_count = 6U;
    r->sample_flags = ROBOT_MOTION_SAMPLE_FLAG_BIAS_PRESENT;
    r->values[0] = x; r->values[1] = y; r->values[2] = z;
    r->values[3] = bx; r->values[4] = by; r->values[5] = bz;
}

static void make_rotation(RobotMotionImuRecord *r,
                          uint32_t sequence,
                          uint64_t timestamp_ns,
                          float qx, float qy, float qz, float qw)
{
    (void)memset(r, 0, sizeof(*r));
    r->sensor_id = ROBOT_MOTION_SENSOR_GAME_ROTATION_VECTOR;
    r->sample_sequence = sequence;
    r->event_timestamp_ns = timestamp_ns;
    r->value_format = ROBOT_MOTION_VALUE_FORMAT_F32_LE;
    r->value_count = 4U;
    r->values[0] = qx; r->values[1] = qy;
    r->values[2] = qz; r->values[3] = qw;
}

static void process_one(RobotMotionDetectorV2 *d,
                        const RobotMotionConfig *c,
                        const RobotMotionImuRecord *r,
                        RobotMotionDetectorV2Result *out)
{
    RobotMotionImuBatch batch;
    (void)memset(&batch, 0, sizeof(batch));
    batch.record_count = 1U;
    batch.records[0] = *r;
    RobotMotionDetectorV2_ProcessBatch(d, c, &batch, out);
}

static void process_pair(RobotMotionDetectorV2 *d,
                          const RobotMotionConfig *c,
                          const RobotMotionImuRecord *first,
                          const RobotMotionImuRecord *second,
                          RobotMotionDetectorV2Result *out)
{
    RobotMotionImuBatch batch;
    (void)memset(&batch, 0, sizeof(batch));
    batch.record_count = 2U;
    batch.records[0] = *first;
    batch.records[1] = *second;
    RobotMotionDetectorV2_ProcessBatch(d, c, &batch, out);
}

static void test_axis_detection_and_rearm_on_linear_acceleration(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.rearm_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, i, 1000000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
        assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }

    make_linear(&sample, 10U, 1100000000ULL, 4.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);

    make_linear(&sample, 11U, 1110000000ULL, 4.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);

    for (i = 0U; i < 3U; i++)
    {
        make_linear(&sample, 12U + i, 1120000000ULL + ((uint64_t)i * 10000000ULL),
                    4.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
        if (i < 2U) assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(result.trigger_sensor_id == ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION);
    assert(result.trigger_sample_sequence == 11U);
    assert(detector.detector_latched == 1U);

    make_linear(&sample, 20U, 1200000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 1U);

    make_linear(&sample, 21U, 1210000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 0U);
}

static void test_tilt_uses_full_angle_and_collects_rotation_window(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;
    const float sin_12 = 0.20791169f;
    const float cos_12 = 0.97814760f;
    const float sin_17_5 = 0.30070580f;
    const float cos_17_5 = 0.95371693f;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.trigger_samples = 2U;

    for (i = 0U; i < ROBOT_MOTION_DETECTOR_EVENT_WINDOW; i++)
    {
        make_rotation(&sample, i, 2000000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, 0.0f, 1.0f);
        process_one(&detector, &config, &sample, &result);
    }

    /* 24 degrees is below the configured 25-degree threshold. */
    make_rotation(&sample, 10U, 2100000000ULL,
                  sin_12, 0.0f, 0.0f, cos_12);
    process_one(&detector, &config, &sample, &result);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    assert(detector.tilt_active == 0U);

    /* 35 degrees asserts TILT; it takes a five-sample post-trigger window. */
    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, 20U + i, 2200000000ULL + ((uint64_t)i * 20000000ULL),
                      sin_17_5, 0.0f, 0.0f, cos_17_5);
        process_one(&detector, &config, &sample, &result);
        if (i < 4U)
            assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_TILT);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(detector.detector_latched == 1U);

    /* 20 degrees remains active; 10 degrees clears the 15-degree rearm edge. */
    make_rotation(&sample, 30U, 2400000000ULL,
                  0.17364818f, 0.0f, 0.0f, 0.98480775f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.tilt_active == 1U);
    make_rotation(&sample, 31U, 2420000000ULL,
                  0.08715574f, 0.0f, 0.0f, 0.99619470f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.tilt_active == 0U);
}

static void test_quaternion_yaw_does_not_activate_tilt(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;
    const float sin_45 = 0.70710678f;
    const float cos_45 = 0.70710678f;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;

    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, i, 2500000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, 0.0f, 1.0f);
        process_one(&detector, &config, &sample, &result);
    }

    /* A 90-degree rotation around world-up changes quaternion yaw only. */
    for (i = 0U; i < 8U; i++)
    {
        make_rotation(&sample, 10U + i,
                      2600000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, sin_45, cos_45);
        process_one(&detector, &config, &sample, &result);
        assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
        assert(detector.rotation_tilt_active == 0U);
        assert(detector.tilt_active == 0U);
    }
}

static void test_quaternion_yaw_does_not_contaminate_tilt_axis(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;
    /* q = q_yaw(90 deg) * q_roll_x(35 deg). */
    const float qx = 0.21263111f;
    const float qy = 0.21263111f;
    const float qz = 0.67437972f;
    const float qw = 0.67437972f;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;

    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, i, 2700000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, 0.0f, 1.0f);
        process_one(&detector, &config, &sample, &result);
    }

    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, 10U + i,
                      2800000000ULL + ((uint64_t)i * 20000000ULL),
                      qx, qy, qz, qw);
        process_one(&detector, &config, &sample, &result);
    }

    assert(result.event_type == ROBOT_MOTION_V2_EVENT_TILT);
    /* Gravity changes only in the sensor Y direction, so the tilt axis is X. */
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(detector.detector_latched == 1U);
}

static void test_multiaxis_window_selects_normalized_dominant_axis(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, i, 3000000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, 0.0f, 1.0f);
        process_one(&detector, &config, &sample, &result);
        make_linear(&sample, i, 3000000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }

    /* Both X and Y cross threshold, but normalized X energy is larger. */
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 10U + i, 3100000000ULL + ((uint64_t)i * 10000000ULL),
                    6.0f, 4.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
        if (i < 4U) assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }

    /* Five new orientation records complete the synchronized event window. */
    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, 20U + i, 3200000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, 0.0f, 1.0f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(detector.detector_latched == 1U);
}

static void test_dominant_axis_uses_normalized_xyz_energy(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, i, 4000000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 10U + i, 4100000000ULL + ((uint64_t)i * 10000000ULL),
                    8.0f, 0.0f, 5.0f);
        process_one(&detector, &config, &sample, &result);
        if (i < 4U) assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
}


static void test_window_profile_preserves_sign_and_threshold_normalization(void)
{
    RobotMotionDetectorV2VectorSample samples[3];
    RobotMotionWindowProfile profile;
    const float thresholds[3] = {4.0f, 2.0f, 4.0f};
    (void)memset(samples, 0, sizeof(samples));

    samples[0].values[0] = -5.0f;
    samples[1].values[0] = -3.0f;
    samples[2].values[0] = 1.0f;
    samples[0].values[1] = 2.0f;
    samples[1].values[1] = 2.0f;
    samples[2].values[1] = 2.0f;

    assert(RobotMotionWindowClassifier_Analyze(samples, 3U, thresholds,
                                               0x03U, &profile) == 1U);
    /* X energy=35, normalized score=35/16; Y energy=12, score=12/4. */
    assert(profile.valid == 1U);
    assert(profile.dominant_axis == 1U);
    assert(profile.dominant_sign == 1);
    assert(profile.axis_energy[0] == 35.0f);
    assert(profile.axis_energy[1] == 12.0f);

    /* A negative dominant pulse must retain its polarity. */
    samples[0].values[1] = -6.0f;
    samples[1].values[1] = -5.0f;
    samples[2].values[1] = -4.0f;
    assert(RobotMotionWindowClassifier_Analyze(samples, 3U, thresholds,
                                               0x03U, &profile) == 1U);
    assert(profile.dominant_axis == 1U);
    assert(profile.dominant_sign == -1);

    /* Equal-magnitude opposite peaks use the latest sensor timestamp, not
     * the physical slot order of the circular window. */
    (void)memset(samples, 0, sizeof(samples));
    samples[0].values[0] = 5.0f;
    samples[0].timestamp_ns = 100U;
    samples[1].values[0] = -5.0f;
    samples[1].timestamp_ns = 200U;
    assert(RobotMotionWindowClassifier_Analyze(samples, 3U, thresholds,
                                               0x01U, &profile) == 1U);
    assert(profile.dominant_axis == 0U);
    assert(profile.dominant_sign == -1);
}



static void test_negative_axis_direction_reaches_result(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 30.0f;

    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, i, 9000000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 10U + i, 9100000000ULL + ((uint64_t)i * 10000000ULL),
                    -4.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X_NEGATIVE);
}


static void test_impact_reports_signed_dominant_axis(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 12.0f;

    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, i, 9200000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 10U + i, 9300000000ULL + ((uint64_t)i * 10000000ULL),
                    -15.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_IMPACT);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X_NEGATIVE);
}

static void test_raw_signal_preprocessor_bias_and_gravity_age(void)
{
    RobotMotionImuRecord raw;
    float gravity[3] = {0.0f, 0.0f, 9.8f};
    float out[3];
    uint8_t compensated = 0U;

    make_accel(&raw, 1U, 1000000000ULL, 1.0f, 2.0f, 10.0f);
    raw.values[3] = 0.1f;
    raw.values[4] = 0.2f;
    raw.values[5] = 0.3f;
    assert(RobotMotionSignal_PrepareRawAcceleration(
        &raw, gravity, 1000000000ULL, 1U, 1010000000ULL,
        out, &compensated) == 1U);
    assert(compensated == 1U);
    assert(out[0] > 0.89f && out[0] < 0.91f);
    assert(out[1] > 1.79f && out[1] < 1.81f);
    assert(out[2] > -0.11f && out[2] < -0.09f);

    assert(RobotMotionSignal_PrepareRawAcceleration(
        &raw, gravity, 1000000000ULL, 1U, 1060000000ULL,
        out, &compensated) == 1U);
    assert(compensated == 0U);
    assert(out[2] > 9.69f && out[2] < 9.71f);
}

static void test_raw_acceleration_uses_fixed_startup_gravity_reference(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;
    uint64_t timestamp;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    /* Stationary startup calibration captures the sensor-frame gravity vector. */
    for (i = 0U; i < 5U; i++)
    {
        timestamp = 5000000000ULL + ((uint64_t)i * 10000000ULL);
        make_accel(&sample, i, timestamp, 0.0f, 0.0f, 9.8f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(detector.gravity_reference_valid == 1U);
    assert(detector.gravity_reference[2] > 9.79f &&
           detector.gravity_reference[2] < 9.81f);

    /* A separate quiet window primes the linear residual baseline at zero. */
    for (i = 0U; i < 5U; i++)
    {
        timestamp = 5100000000ULL + ((uint64_t)i * 10000000ULL);
        make_accel(&sample, 10U + i, timestamp, 0.0f, 0.0f, 9.8f);
        process_one(&detector, &config, &sample, &result);
        assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }

    /* A changing Android GRAVITY stream must not move the fixed reference. */
    for (i = 0U; i < 5U; i++)
    {
        timestamp = 5200000000ULL + ((uint64_t)i * 10000000ULL);
        make_gravity(&sample, 20U + i, timestamp, 0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
        make_accel(&sample, 20U + i, timestamp, 0.0f, 0.0f, 14.0f);
        process_one(&detector, &config, &sample, &result);
        if (i < 4U) assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_Z);
    assert(detector.gravity_reference[2] > 9.79f &&
           detector.gravity_reference[2] < 9.81f);
}


static void test_rearm_uses_compensated_signal_not_detection_baseline(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionDetectorV2Diagnostic diagnostic;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.rearm_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    /* Synthetic sensor offset is learned by the detection-only baseline. */
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, i, 6400000000ULL + ((uint64_t)i * 10000000ULL),
                    3.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }

    /* A +4 m/s^2 residual crosses X while the raw compensated signal is 7. */
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 10U + i, 6500000000ULL + ((uint64_t)i * 10000000ULL),
                    7.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(detector.detector_latched == 1U);

    /* Detection residual is zero, but compensated signal is still outside
     * the rearm band. The latch must remain set. */
    for (i = 0U; i < 3U; i++)
    {
        make_linear(&sample, 20U + i, 6600000000ULL + ((uint64_t)i * 10000000ULL),
                    3.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    RobotMotionDetectorV2_GetDiagnostic(&detector, 6630000000ULL, &diagnostic);
    assert(detector.detector_latched == 1U);
    assert(detector.rearm_count == 0U);
    assert((diagnostic.rearm_block_mask & ROBOT_MOTION_DIAG_BLOCK_AXIS_X) != 0U);

    /* A true zero compensated signal satisfies the release stability window. */
    make_linear(&sample, 30U, 6700000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 1U);
    make_linear(&sample, 31U, 6710000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 0U);
}

static void test_positive_z_latch_requires_negative_z_before_rearm(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionDetectorV2Diagnostic diagnostic;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.rearm_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, i, 6000000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 10U + i, 6100000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 5.0f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_Z);
    assert(detector.detector_latched == 1U);
    assert(detector.latched_requires_negative_z == 1U);

    /* Quiet samples alone cannot release a positive-Z lift latch. */
    for (i = 0U; i < 3U; i++)
    {
        make_linear(&sample, 20U + i, 6200000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    RobotMotionDetectorV2_GetDiagnostic(&detector, 6230000000ULL, &diagnostic);
    assert(detector.detector_latched == 1U);
    assert(detector.rearm_count == 0U);
    assert((diagnostic.rearm_block_mask &
            ROBOT_MOTION_DIAG_BLOCK_RELEASE_DIRECTION) != 0U);

    /* Negative Z marks the lowering phase; it is not itself a release sample. */
    make_linear(&sample, 30U, 6300000000ULL, 0.0f, 0.0f, -2.5f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.latched_negative_z_seen == 1U);
    assert(detector.detector_latched == 1U);

    /* Release still requires the configured consecutive quiet samples. */
    make_linear(&sample, 31U, 6310000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 1U);
    make_linear(&sample, 32U, 6320000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 0U);
}

static void test_direct_linear_acceleration_has_priority_over_raw_accel(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord raw;
    RobotMotionImuRecord linear;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.impact_threshold_mps2 = 20.0f;

    /* Prime the baseline using the direct linear channel; raw data is diagnostic. */
    for (i = 0U; i < 5U; i++)
    {
        uint64_t timestamp = 7000000000ULL + ((uint64_t)i * 10000000ULL);
        make_accel(&raw, i, timestamp, 0.0f, 0.0f, 9.8f);
        make_linear(&linear, i, timestamp, 0.0f, 0.0f, 0.0f);
        process_pair(&detector, &config, &raw, &linear, &result);
        assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }

    /* A raw acceleration spike must not override a zero gravity-compensated vector. */
    for (i = 0U; i < 5U; i++)
    {
        uint64_t timestamp = 7100000000ULL + ((uint64_t)i * 10000000ULL);
        make_accel(&raw, 10U + i, timestamp, 40.0f, 0.0f, 9.8f);
        make_linear(&linear, 10U + i, timestamp, 0.0f, 0.0f, 0.0f);
        process_pair(&detector, &config, &raw, &linear, &result);
        assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }

    /* When the direct linear channel crosses X, it becomes the event source. */
    for (i = 0U; i < 5U; i++)
    {
        uint64_t timestamp = 7200000000ULL + ((uint64_t)i * 10000000ULL);
        make_accel(&raw, 20U + i, timestamp, 40.0f, 0.0f, 9.8f);
        make_linear(&linear, 20U + i, timestamp, 4.0f, 0.0f, 0.0f);
        process_pair(&detector, &config, &raw, &linear, &result);
        if (i < 4U) assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_AXIS_DEVIATION);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(result.trigger_sensor_id == ROBOT_MOTION_SENSOR_LINEAR_ACCELERATION);
}


static void test_gyro_integrates_rate_and_triggers_tilt_with_gravity_reference(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;

    make_rotation(&sample, 100U, 7900000000ULL,
                  0.0f, 0.0f, 0.0f, 1.0f);
    process_one(&detector, &config, &sample, &result);

    for (i = 0U; i < 80U; i++)
    {
        make_gyro(&sample, i, 8000000000ULL + ((uint64_t)i * 10000000ULL),
                  1.1f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
        if (result.event_type != ROBOT_MOTION_V2_EVENT_NONE)
            break;
    }
    assert(detector.gyro_gravity_direction[1] > 0.25f);
    assert(detector.gyro_tilt_active == 1U);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_TILT);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(result.trigger_sensor_id == ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED);
    assert(detector.tilt_active == 1U);
}


static void test_gyro_tilt_uses_raw_accel_startup_gravity_reference(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.baseline_window_samples = 5U;
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;

    /* The selected raw accelerometer path captures the fixed startup gravity. */
    for (i = 0U; i < 5U; i++)
    {
        make_accel(&sample, i,
                   11500000000ULL + ((uint64_t)i * 10000000ULL),
                   0.0f, 0.0f, 9.80665f);
        process_one(&detector, &config, &sample, &result);
    }
    assert(detector.gravity_reference_valid == 1U);
    assert(detector.reference_gravity_direction_valid == 1U);

    /* Prime the existing raw residual baseline before the gyro event. */
    for (i = 0U; i < 5U; i++)
    {
        make_accel(&sample, 10U + i,
                   11600000000ULL + ((uint64_t)i * 10000000ULL),
                   0.0f, 0.0f, 9.80665f);
        process_one(&detector, &config, &sample, &result);
    }

    for (i = 0U; i < 80U; i++)
    {
        make_gyro(&sample, 20U + i,
                  11700000000ULL + ((uint64_t)i * 10000000ULL),
                  1.1f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
        if (result.event_type != ROBOT_MOTION_V2_EVENT_NONE)
            break;
    }

    assert(detector.gyro_tilt_active == 1U);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_TILT);
    assert(result.axis_id == ROBOT_MOTION_V2_AXIS_X);
    assert(result.trigger_sensor_id ==
           ROBOT_MOTION_SENSOR_GYROSCOPE_UNCALIBRATED);
}

static void test_gyro_does_not_integrate_transport_gaps(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    make_rotation(&sample, 0U, 9900000000ULL,
                  0.0f, 0.0f, 0.0f, 1.0f);
    process_one(&detector, &config, &sample, &result);
    make_gyro(&sample, 1U, 10000000000ULL, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    make_gyro(&sample, 2U, 10100000000ULL, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.gyro_gravity_direction[1] == 0.0f);

    make_gyro(&sample, 3U, 10110000000ULL, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.gyro_gravity_direction[1] > 0.009f);
    assert(detector.gyro_gravity_direction[1] < 0.011f);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
}

static void test_gyro_yaw_about_tilted_gravity_does_not_activate_tilt(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionImuRecord sample;
    uint32_t i;
    const float sin_15 = 0.25881905f;
    const float cos_15 = 0.96592583f;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;

    /* Establish a 30-degree X tilt; gravity in sensor axes is (0,sin30,cos30). */
    make_rotation(&sample, 1U, 12000000000ULL,
                  sin_15, 0.0f, 0.0f, cos_15);
    process_one(&detector, &config, &sample, &result);

    /* Angular velocity parallel to gravity is yaw, not a change in tilt. */
    for (i = 0U; i < 80U; i++)
    {
        make_gyro(&sample, 10U + i,
                  12010000000ULL + ((uint64_t)i * 10000000ULL),
                  0.0f, 0.55f, 0.95262794f, 0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }

    assert(detector.gyro_tilt_active == 0U);
    assert(detector.tilt_active == 0U);
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_NONE);
}

static void test_tilt_rearm_block_is_visible(void)
{
    RobotMotionDetectorV2 detector;
    RobotMotionConfig config;
    RobotMotionDetectorV2Result result;
    RobotMotionDetectorV2Diagnostic diagnostic;
    RobotMotionImuRecord sample;
    uint32_t i;
    const float sin_17_5 = 0.30070580f;
    const float cos_17_5 = 0.95371693f;

    RobotMotionDetectorV2_Init(&detector);
    RobotMotionConfig_Defaults(&config);
    config.trigger_samples = 2U;
    config.cooldown_ms = 0U;
    config.baseline_window_samples = 5U;
    config.rearm_samples = 2U;

    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, i, 6000000000ULL + ((uint64_t)i * 20000000ULL),
                      0.0f, 0.0f, 0.0f, 1.0f);
        process_one(&detector, &config, &sample, &result);
    }
    for (i = 0U; i < 5U; i++)
    {
        make_rotation(&sample, 10U + i, 6100000000ULL + ((uint64_t)i * 20000000ULL),
                      sin_17_5, 0.0f, 0.0f, cos_17_5);
        process_one(&detector, &config, &sample, &result);
    }
    assert(result.event_type == ROBOT_MOTION_V2_EVENT_TILT);
    assert(detector.detector_latched == 1U);

    for (i = 0U; i < 5U; i++)
    {
        make_linear(&sample, 100U + i, 6300000000ULL + ((uint64_t)i * 10000000ULL),
                    0.0f, 0.0f, 0.0f);
        process_one(&detector, &config, &sample, &result);
    }
    RobotMotionDetectorV2_GetDiagnostic(&detector, 6350000000ULL, &diagnostic);
    assert((diagnostic.state_flags & ROBOT_MOTION_DIAG_STATE_LATCHED) != 0U);
    assert((diagnostic.state_flags & ROBOT_MOTION_DIAG_STATE_TILT_ACTIVE) != 0U);
    assert((diagnostic.state_flags & ROBOT_MOTION_DIAG_STATE_REFERENCE_VALID) != 0U);
    assert((diagnostic.rearm_block_mask & ROBOT_MOTION_DIAG_BLOCK_TILT) != 0U);
    assert(diagnostic.rearm_count == 0U);

    /* Returning to the reference orientation releases the single global latch. */
    make_rotation(&sample, 200U, 6400000000ULL,
                  0.08715574f, 0.0f, 0.0f, 0.99619470f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.tilt_active == 0U);
    make_linear(&sample, 201U, 6420000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 1U);
    make_linear(&sample, 202U, 6440000000ULL, 0.0f, 0.0f, 0.0f);
    process_one(&detector, &config, &sample, &result);
    assert(detector.detector_latched == 0U);
}

int main(void)
{
    test_axis_detection_and_rearm_on_linear_acceleration();
    test_tilt_uses_full_angle_and_collects_rotation_window();
    test_quaternion_yaw_does_not_activate_tilt();
    test_quaternion_yaw_does_not_contaminate_tilt_axis();
    test_multiaxis_window_selects_normalized_dominant_axis();
    test_dominant_axis_uses_normalized_xyz_energy();
    test_window_profile_preserves_sign_and_threshold_normalization();
    test_raw_signal_preprocessor_bias_and_gravity_age();
    test_negative_axis_direction_reaches_result();
    test_impact_reports_signed_dominant_axis();
    test_gyro_integrates_rate_and_triggers_tilt_with_gravity_reference();
    test_gyro_tilt_uses_raw_accel_startup_gravity_reference();
    test_gyro_does_not_integrate_transport_gaps();
    test_gyro_yaw_about_tilted_gravity_does_not_activate_tilt();
    test_raw_acceleration_uses_fixed_startup_gravity_reference();
    test_positive_z_latch_requires_negative_z_before_rearm();
    test_rearm_uses_compensated_signal_not_detection_baseline();
    test_direct_linear_acceleration_has_priority_over_raw_accel();
    test_tilt_rearm_block_is_visible();
    puts("ROBOT MOTION DETECTOR V2 tests: PASS");
    return 0;
}
