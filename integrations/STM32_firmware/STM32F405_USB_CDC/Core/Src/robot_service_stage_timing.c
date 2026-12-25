#include "robot_service_stage_timing.h"

#include <stddef.h>
#include <string.h>

void RobotServiceStageTiming_Init(RobotServiceStageTimingProbe *probe)
{
    if (probe != NULL)
        (void)memset(probe, 0, sizeof(*probe));
}

uint8_t RobotServiceStageTiming_Record(
    RobotServiceStageTimingProbe *probe,
    RobotServiceStageId stage,
    uint32_t duration_us)
{
    RobotServiceStageTimingStats *stats;

    if ((probe == NULL) ||
        (stage < ROBOT_SERVICE_STAGE_CONTROL_SCHEDULER_BLOCK) ||
        (stage > ROBOT_SERVICE_STAGE_COUNT))
        return 0U;

    stats = &probe->stage[(uint8_t)stage];
    stats->last_duration_us = duration_us;
    if ((stats->sample_count == 0U) ||
        (duration_us > stats->max_duration_us))
        stats->max_duration_us = duration_us;
    stats->sample_count++;
    return 1U;
}

uint8_t RobotServiceStageTiming_Take(
    RobotServiceStageTimingProbe *probe,
    RobotServiceStageId stage,
    RobotServiceStageTimingStats *out_stats)
{
    if ((probe == NULL) || (out_stats == NULL) ||
        (stage < ROBOT_SERVICE_STAGE_CONTROL_SCHEDULER_BLOCK) ||
        (stage > ROBOT_SERVICE_STAGE_COUNT))
        return 0U;

    *out_stats = probe->stage[(uint8_t)stage];
    (void)memset(&probe->stage[(uint8_t)stage], 0,
                 sizeof(probe->stage[(uint8_t)stage]));
    return (out_stats->sample_count != 0U) ? 1U : 0U;
}
