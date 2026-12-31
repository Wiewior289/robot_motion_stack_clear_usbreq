#include "robot_motion_window_classifier.h"

#include <string.h>

static float abs_f(float v) { return (v < 0.0f) ? -v : v; }

uint8_t RobotMotionWindowClassifier_Analyze(
    const RobotMotionDetectorV2VectorSample *samples,
    uint8_t sample_count,
    const float axis_threshold_mps2[3],
    uint8_t candidate_mask,
    RobotMotionWindowProfile *out)
{
    uint8_t i, axis, best_axis = 0U;
    float best_score = -1.0f;
    if ((samples == 0) || (axis_threshold_mps2 == 0) || (out == 0) ||
        (sample_count == 0U) || (sample_count > ROBOT_MOTION_DETECTOR_EVENT_WINDOW))
        return 0U;

    (void)memset(out, 0, sizeof(*out));
    for (axis = 0U; axis < 3U; axis++)
    {
        float peak = 0.0f;
        uint64_t peak_timestamp_ns = 0U;
        int8_t sign = 0;
        float threshold = axis_threshold_mps2[axis];
        if (!(threshold > 0.0f))
            return 0U;
        for (i = 0U; i < sample_count; i++)
        {
            float v = samples[i].values[axis];
            float a = abs_f(v);
            out->axis_energy[axis] += v * v;
            if ((a > peak) ||
                ((a == peak) && (a > 0.0f) &&
                 (samples[i].timestamp_ns > peak_timestamp_ns)))
            {
                peak = a;
                peak_timestamp_ns = samples[i].timestamp_ns;
                sign = (v < 0.0f) ? -1 : 1;
            }
        }
        out->peak_abs[axis] = peak;
        out->normalized_score[axis] =
            out->axis_energy[axis] / (threshold * threshold);
        if (((candidate_mask & (uint8_t)(1U << axis)) != 0U) &&
            (out->normalized_score[axis] > best_score))
        {
            best_score = out->normalized_score[axis];
            best_axis = axis;
            out->dominant_sign = sign;
        }
    }
    if (best_score < 0.0f)
        return 0U;
    out->dominant_axis = best_axis;
    out->valid = 1U;
    return 1U;
}
