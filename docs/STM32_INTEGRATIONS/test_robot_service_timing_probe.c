#include "robot_service_timing_probe.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    RobotServiceTimingProbe probe;
    RobotServiceTimingProbeSnapshot snapshot;

    RobotServiceTimingProbe_Init(&probe);
    assert(RobotServiceTimingProbe_GetSnapshot(&probe, &snapshot) == 1U);
    assert(snapshot.sample_count == 0U);

    assert(RobotServiceTimingProbe_Begin(&probe, 100U) == 1U);
    assert(RobotServiceTimingProbe_Begin(&probe, 101U) == 0U);
    assert(RobotServiceTimingProbe_End(&probe, 108U) == 1U);
    assert(RobotServiceTimingProbe_End(&probe, 109U) == 0U);

    assert(RobotServiceTimingProbe_Begin(&probe, 120U) == 1U);
    assert(RobotServiceTimingProbe_End(&probe, 131U) == 1U);

    assert(RobotServiceTimingProbe_GetSnapshot(&probe, &snapshot) == 1U);
    assert(snapshot.sample_count == 2U);
    assert(snapshot.last_execution_us == 11U);
    assert(snapshot.max_execution_us == 11U);
    assert(snapshot.last_entry_interval_us == 20U);
    assert(snapshot.max_entry_interval_us == 20U);
    assert(snapshot.invalid_call_count == 2U);
    assert(RobotServiceTimingProbe_Reset(&probe) == 1U);

    assert(RobotServiceTimingProbe_Begin(&probe, 0xFFFFFFF0UL) == 1U);
    assert(RobotServiceTimingProbe_End(&probe, 0x00000005UL) == 1U);
    assert(RobotServiceTimingProbe_Begin(&probe, 0x00000020UL) == 1U);
    assert(RobotServiceTimingProbe_End(&probe, 0x00000024UL) == 1U);

    assert(RobotServiceTimingProbe_GetSnapshot(&probe, &snapshot) == 1U);
    assert(snapshot.last_execution_us == 4U);
    assert(snapshot.max_execution_us == 21U);
    assert(snapshot.last_entry_interval_us == 48U);
    assert(snapshot.max_entry_interval_us == 48U);
    assert(snapshot.sample_count == 2U);

    assert(RobotServiceTimingProbe_Begin(&probe, 200U) == 1U);
    assert(RobotServiceTimingProbe_GetSnapshot(&probe, &snapshot) == 1U);
    assert(snapshot.sample_count == 2U);
    assert(RobotServiceTimingProbe_Reset(&probe) == 0U);
    assert(RobotServiceTimingProbe_End(&probe, 202U) == 1U);
    assert(RobotServiceTimingProbe_Reset(&probe) == 1U);
    assert(RobotServiceTimingProbe_GetSnapshot(&probe, &snapshot) == 1U);
    assert(snapshot.sample_count == 0U);
    assert(snapshot.max_execution_us == 0U);
    assert(snapshot.max_entry_interval_us == 0U);

    assert(RobotServiceTimingProbe_Begin(NULL, 0U) == 0U);
    assert(RobotServiceTimingProbe_End(NULL, 0U) == 0U);
    assert(RobotServiceTimingProbe_GetSnapshot(NULL, &snapshot) == 0U);
    assert(RobotServiceTimingProbe_GetSnapshot(&probe, NULL) == 0U);
    assert(RobotServiceTimingProbe_Reset(NULL) == 0U);

    (void)puts("robot service timing probe tests: PASS");
    return 0;
}
