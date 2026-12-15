#include "robot_wheel_startup_acquisition.h"
#include <limits.h>
#include <stddef.h>
uint8_t RobotWheelStartupAcquisition_ValidateConfig(const RobotWheelStartupAcquisitionConfig *config)
{
 if ((config == NULL) || (config->startup_duty_permille == 0U) ||
     (config->startup_duty_permille > ROBOT_WHEEL_STARTUP_DUTY_MAX_PERMILLE) ||
     (config->first_edge_timeout_us == 0U) || (config->first_edge_timeout_us > (uint32_t)INT32_MAX) ||
     (config->pulse_period_timeout_us == 0U) || (config->pulse_period_timeout_us > (uint32_t)INT32_MAX)) return 0U;
 return 1U;
}
uint8_t RobotWheelStartupAcquisition_Begin(RobotWheelStartupAcquisition *acquisition,
 const RobotWheelStartupAcquisitionConfig *config, uint32_t baseline_pulse_count, uint32_t now_us)
{
 if ((acquisition == NULL) || !RobotWheelStartupAcquisition_ValidateConfig(config)) return 0U;
 acquisition->baseline_pulse_count=baseline_pulse_count; acquisition->started_at_us=now_us;
 acquisition->first_edge_at_us=0U; acquisition->status=ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE; return 1U;
}
RobotWheelStartupAcquisitionResult RobotWheelStartupAcquisition_Update(
 RobotWheelStartupAcquisition *acquisition, const RobotWheelStartupAcquisitionConfig *config,
 uint32_t pulse_count, uint8_t feedback_valid, uint32_t now_us)
{
 uint32_t elapsed_us;
 if ((acquisition == NULL) || !RobotWheelStartupAcquisition_ValidateConfig(config) || (feedback_valid>1U))
  return ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT;
 if (acquisition->status==ROBOT_WHEEL_STARTUP_READY) return ROBOT_WHEEL_STARTUP_OK;
 if (acquisition->status==ROBOT_WHEEL_STARTUP_FAULT) return ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT;
 if ((acquisition->status!=ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE) &&
     (acquisition->status!=ROBOT_WHEEL_STARTUP_WAIT_PERIOD)) return ROBOT_WHEEL_STARTUP_INVALID_ARGUMENT;
 if (acquisition->status==ROBOT_WHEEL_STARTUP_WAIT_FIRST_EDGE) {
  elapsed_us=now_us-acquisition->started_at_us;
  if (elapsed_us>config->first_edge_timeout_us) {
   acquisition->status=ROBOT_WHEEL_STARTUP_FAULT; return ROBOT_WHEEL_STARTUP_FIRST_EDGE_TIMEOUT;
  }
  if ((pulse_count-acquisition->baseline_pulse_count)==0U) return ROBOT_WHEEL_STARTUP_OK;
  acquisition->first_edge_at_us=now_us; acquisition->status=ROBOT_WHEEL_STARTUP_WAIT_PERIOD;
 }
 if (feedback_valid!=0U) { acquisition->status=ROBOT_WHEEL_STARTUP_READY; return ROBOT_WHEEL_STARTUP_OK; }
 elapsed_us=now_us-acquisition->first_edge_at_us;
 if (elapsed_us>config->pulse_period_timeout_us) {
  acquisition->status=ROBOT_WHEEL_STARTUP_FAULT; return ROBOT_WHEEL_STARTUP_PERIOD_TIMEOUT;
 }
 return ROBOT_WHEEL_STARTUP_OK;
}
void RobotWheelStartupAcquisition_Cancel(RobotWheelStartupAcquisition *acquisition)
{
 if (acquisition==NULL) return;
 acquisition->baseline_pulse_count=0U; acquisition->started_at_us=0U;
 acquisition->first_edge_at_us=0U; acquisition->status=ROBOT_WHEEL_STARTUP_IDLE;
}
