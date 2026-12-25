#include "robot_service_stage_timing.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    RobotServiceStageTimingProbe probe;
    RobotServiceStageTimingStats stats;

    (void)memset(&probe, 0xA5, sizeof(probe));
    RobotServiceStageTiming_Init(&probe);
    assert(RobotServiceStageTiming_Record(
        &probe, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, 12U) == 1U);
    assert(RobotServiceStageTiming_Record(
        &probe, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, 27U) == 1U);
    assert(RobotServiceStageTiming_Record(
        &probe, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, 8U) == 1U);
    assert(RobotServiceStageTiming_Take(
        &probe, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, &stats) == 1U);
    assert(stats.last_duration_us == 8U);
    assert(stats.max_duration_us == 27U);
    assert(stats.sample_count == 3U);
    assert(RobotServiceStageTiming_Take(
        &probe, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, &stats) == 0U);
    assert(stats.last_duration_us == 0U);
    assert(stats.max_duration_us == 0U);
    assert(stats.sample_count == 0U);

    /* A zero-duration sample is valid when TIM2 does not advance. */
    assert(RobotServiceStageTiming_Record(
        &probe, ROBOT_SERVICE_STAGE_I2C_TRANSPORT_SERVICE, 0U) == 1U);
    assert(RobotServiceStageTiming_Take(
        &probe, ROBOT_SERVICE_STAGE_I2C_TRANSPORT_SERVICE, &stats) == 1U);
    assert(stats.sample_count == 1U);
    assert(stats.last_duration_us == 0U);
    assert(stats.max_duration_us == 0U);

    assert(RobotServiceStageTiming_Record(
        NULL, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, 1U) == 0U);
    assert(RobotServiceStageTiming_Record(
        &probe, (RobotServiceStageId)0U, 1U) == 0U);
    assert(RobotServiceStageTiming_Record(
        &probe, (RobotServiceStageId)99U, 1U) == 0U);
    assert(RobotServiceStageTiming_Take(
        &probe, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, NULL) == 0U);
    assert(RobotServiceStageTiming_Take(
        NULL, ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, &stats) == 0U);
    puts("robot service stage timing tests: PASS");
    return 0;
}
