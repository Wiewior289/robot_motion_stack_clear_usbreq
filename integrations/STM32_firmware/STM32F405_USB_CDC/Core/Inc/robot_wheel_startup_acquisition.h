#ifndef ROBOT_WHEEL_STARTUP_ACQUISITION_H
#define ROBOT_WHEEL_STARTUP_ACQUISITION_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define ROBOT_WHEEL_STARTUP_DUTY_MAX_PERMILLE 1000U
#define ROBOT_WHEEL_STARTUP_RAMP_MAX_PERMILLE 1000U
#define ROBOT_WHEEL_STARTUP_DUTY_STEP_PERMILLE 75U
#define ROBOT_WHEEL_STARTUP_DUTY_STEP_INTERVAL_US 30000UL
typedef enum {
 ROBOT_WHEEL_STARTUP_IDLE = 0U,
 ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE,
 ROBOT_WHEEL_STARTUP_WAIT_PERIOD,
 ROBOT_WHEEL_STARTUP_READY,
 ROBOT_WHEEL_STARTUP_FAULT
} RobotWheelStartupAcquisitionStatus;
typedef enum {
 ROBOT_WHEEL_STARTUP_OK = 0U,
 ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT,
 ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT,
 ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT
} RobotWheelStartupAcquisitionResult;
typedef struct {
 uint16_t startup_duty_permille;
 uint32_t first_edge_timeout_us;
 uint32_t pulse_period_timeout_us;
} RobotWheelStartupAcquisitionConfig;
typedef struct {
 uint32_t baseline_pulse_count;
 uint32_t started_at_us;
 uint32_t first_edge_at_us;
 uint32_t last_duty_step_at_us;
 uint16_t current_duty_permille;
 RobotWheelStartupAcquisitionStatus status;
} RobotWheelStartupAcquisition;
uint8_t RobotWheelStartupAcquisition_ValidateConfig(const RobotWheelStartupAcquisitionConfig *config);
uint8_t RobotWheelStartupAcquisition_Begin(RobotWheelStartupAcquisition *acquisition, const RobotWheelStartupAcquisitionConfig *config, uint32_t baseline_pulse_count, uint32_t now_us);
RobotWheelStartupAcquisitionResult RobotWheelStartupAcquisition_Update(
    RobotWheelStartupAcquisition *acquisition,
    const RobotWheelStartupAcquisitionConfig *config,
    uint32_t pulse_count,
    uint32_t last_edge_timestamp_us,
    uint8_t feedback_valid,
    uint32_t now_us);
void RobotWheelStartupAcquisition_Cancel(RobotWheelStartupAcquisition *acquisition);
#ifdef __cplusplus
}
#endif
#endif
