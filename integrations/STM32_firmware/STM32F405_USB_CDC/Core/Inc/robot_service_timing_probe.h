#ifndef ROBOT_SERVICE_TIMING_PROBE_H
#define ROBOT_SERVICE_TIMING_PROBE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint32_t sample_count;
    uint32_t last_execution_us;
    uint32_t max_execution_us;
    uint32_t last_entry_interval_us;
    uint32_t max_entry_interval_us;
    uint32_t invalid_call_count;
} RobotServiceTimingProbeSnapshot;

typedef struct
{
    RobotServiceTimingProbeSnapshot stats;
    uint32_t previous_entry_us;
    uint32_t current_entry_us;
    uint8_t has_previous_entry;
    uint8_t active;
} RobotServiceTimingProbe;

void RobotServiceTimingProbe_Init(RobotServiceTimingProbe *probe);
uint8_t RobotServiceTimingProbe_Begin(RobotServiceTimingProbe *probe,
                                      uint32_t now_us);
uint8_t RobotServiceTimingProbe_End(RobotServiceTimingProbe *probe,
                                    uint32_t now_us);
uint8_t RobotServiceTimingProbe_GetSnapshot(
    const RobotServiceTimingProbe *probe,
    RobotServiceTimingProbeSnapshot *out_snapshot);
uint8_t RobotServiceTimingProbe_Reset(RobotServiceTimingProbe *probe);

#ifdef __cplusplus
}
#endif

#endif
