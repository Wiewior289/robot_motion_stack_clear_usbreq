#include "robot_service_timing_probe.h"

#include <stddef.h>
#include <string.h>

void RobotServiceTimingProbe_Init(RobotServiceTimingProbe *probe)
{
    if (probe != NULL)
    {
        (void)memset(probe, 0, sizeof(*probe));
    }
}

uint8_t RobotServiceTimingProbe_Begin(RobotServiceTimingProbe *probe,
                                      uint32_t now_us)
{
    uint32_t interval_us;

    if (probe == NULL)
    {
        return 0U;
    }

    if (probe->active != 0U)
    {
        probe->stats.invalid_call_count++;
        return 0U;
    }

    if (probe->has_previous_entry != 0U)
    {
        interval_us = (uint32_t)(now_us - probe->previous_entry_us);
        probe->stats.last_entry_interval_us = interval_us;
        if (interval_us > probe->stats.max_entry_interval_us)
        {
            probe->stats.max_entry_interval_us = interval_us;
        }
    }
    else
    {
        probe->stats.last_entry_interval_us = 0U;
    }

    probe->current_entry_us = now_us;
    probe->previous_entry_us = now_us;
    probe->has_previous_entry = 1U;
    probe->active = 1U;
    return 1U;
}

uint8_t RobotServiceTimingProbe_End(RobotServiceTimingProbe *probe,
                                    uint32_t now_us)
{
    uint32_t execution_us;

    if (probe == NULL)
    {
        return 0U;
    }

    if (probe->active == 0U)
    {
        probe->stats.invalid_call_count++;
        return 0U;
    }

    execution_us = (uint32_t)(now_us - probe->current_entry_us);
    probe->stats.last_execution_us = execution_us;
    if (execution_us > probe->stats.max_execution_us)
    {
        probe->stats.max_execution_us = execution_us;
    }

    probe->stats.sample_count++;
    probe->active = 0U;
    return 1U;
}

uint8_t RobotServiceTimingProbe_GetSnapshot(
    const RobotServiceTimingProbe *probe,
    RobotServiceTimingProbeSnapshot *out_snapshot)
{
    if ((probe == NULL) || (out_snapshot == NULL) || (probe->active != 0U))
    {
        return 0U;
    }

    *out_snapshot = probe->stats;
    return 1U;
}

uint8_t RobotServiceTimingProbe_Reset(RobotServiceTimingProbe *probe)
{
    if ((probe == NULL) || (probe->active != 0U))
    {
        return 0U;
    }

    (void)memset(&probe->stats, 0, sizeof(probe->stats));
    probe->has_previous_entry = 0U;
    probe->previous_entry_us = 0U;
    probe->current_entry_us = 0U;
    return 1U;
}
