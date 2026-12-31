#ifndef ROBOT_MOTION_WINDOW_CLASSIFIER_H
#define ROBOT_MOTION_WINDOW_CLASSIFIER_H

#include <stdint.h>
#include "robot_motion_detector_v2.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint8_t valid;
    uint8_t dominant_axis; /* 0=X, 1=Y, 2=Z */
    int8_t dominant_sign;  /* -1 or +1, taken from the largest absolute sample */
    float axis_energy[3];
    float normalized_score[3];
    float peak_abs[3];
} RobotMotionWindowProfile;

/*
 * Analyze the complete XYZ window without discarding signed samples.
 * Only axes present in candidate_mask can win. The normalized score is
 * energy / threshold^2, so unequal axis thresholds remain comparable.
 */
uint8_t RobotMotionWindowClassifier_Analyze(
    const RobotMotionDetectorV2VectorSample *samples,
    uint8_t sample_count,
    const float axis_threshold_mps2[3],
    uint8_t candidate_mask,
    RobotMotionWindowProfile *out_profile);

#ifdef __cplusplus
}
#endif
#endif
