#include "robot_firmware_app.h"

#include "czar_protocol.h"
#include "robot_motion_bench.h"
#include "robot_motion_controller.h"
#include "robot_service_timing_probe.h"
#include "robot_service_stage_timing.h"
#include "robot_control_scheduler.h"
#include "robot_relay_permit_policy.h"
#include "robot_motion_diagnostic_v1.h"
#include "robot_uart_trace.h"
#if ROBOT_UART_TRACE_ENABLE && !defined(ROBOT_FIRMWARE_APP_HOST_TEST)
#include "usart.h"
#endif
#include "lcd_diagnostic.h"

#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
#include "tim.h"
#include "usbd_cdc_if.h"
#else
#include "main.h"
#include "i2c.h"
#include "tim.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"
#include "robot_stm32_vacuum_platform_adapter.h"
#include "robot_wheel_encoder.h"
#include "robot_estop_relay.h"
#include "robot_motion_led.h"
#include "lcd2004_board_config.h"
#include "lcd2004_driver.h"
#include "lcd_diagnostic.h"
#include "lcd_renderer.h"
#include "i2c_async_transport.h"
#endif

#include <string.h>

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
extern USBD_HandleTypeDef hUsbDeviceFS;
#endif

#define CZAR_RX_CHUNK_SIZE 256U

#define CZAR_ACK_TIMEOUT_US       100000UL
#define CZAR_RESPONSE_MAX_RETRIES  3U
#define CZAR_TRACE_CAPACITY        128U
#define MOTION_TRACE_CAPACITY      512U

#ifndef ROBOT_FIRMWARE_ENABLE_SWD_TRACE
#define ROBOT_FIRMWARE_ENABLE_SWD_TRACE 0
#endif

typedef enum
{
  CZAR_TX_IDLE = 0U,
  CZAR_TX_PENDING,
  CZAR_TX_IN_FLIGHT,
  CZAR_TX_WAIT_ACK,
  CZAR_TX_RETRY_PENDING
} CzarTxState;

typedef enum
{
  CZAR_TRACE_REQUEST_ACCEPTED = 1U,
  CZAR_TRACE_REQUEST_REJECTED_BUSY,
  CZAR_TRACE_RESPONSE_SUBMITTED,
  CZAR_TRACE_RESPONSE_TX_COMPLETE,
  CZAR_TRACE_RESPONSE_RETRY_SUBMITTED,
  CZAR_TRACE_ACK_TIMEOUT,
  CZAR_TRACE_ACK_RECEIVED,
  CZAR_TRACE_ACK_STALE,
  CZAR_TRACE_REQUEST_QUEUED_WAIT_ACK,
  CZAR_TRACE_DUPLICATE_REQUEST,
  CZAR_TRACE_RETRY_EXHAUSTED,
  CZAR_TRACE_TX_SUBMIT_FAILURE
} CzarTraceCode;

typedef struct
{
  uint32_t timestamp_us;
  uint32_t session_id;
  uint32_t sequence;
  uint16_t event_code;
  uint8_t attempt;
  uint8_t reserved;
} CzarTraceRecord;

typedef struct
{
  uint32_t timestamp_us;
  uint32_t batch_message_id;
  uint32_t sample_sequence;
  uint16_t event_code;
  uint16_t sensor_id;
} MotionTraceRecord;

typedef enum
{
  MOTION_TRACE_SAMPLE_INGRESS = 1U,
  MOTION_TRACE_TRIGGER_MARKED,
  MOTION_TRACE_WINDOW_READY,
  MOTION_TRACE_CLASSIFICATION_DONE,
  MOTION_TRACE_FEEDBACK_TX_SUBMITTED,
  MOTION_TRACE_FEEDBACK_TX_COMPLETE,
  MOTION_TRACE_FEEDBACK_TX_RETRY_SUBMITTED
} MotionTraceCode;

/* SWD-visible event rings; detector trace never consumes USB bandwidth. */
#if ROBOT_FIRMWARE_ENABLE_SWD_TRACE
volatile CzarTraceRecord czar_trace_log[CZAR_TRACE_CAPACITY];
volatile uint32_t czar_trace_write_index;
#endif
volatile uint32_t czar_diag_requests_accepted;
volatile uint32_t czar_diag_requests_rejected_busy;
volatile uint32_t czar_diag_responses_submitted;
volatile uint32_t czar_diag_responses_tx_complete;
volatile uint32_t czar_diag_response_retries;
volatile uint32_t czar_diag_ack_timeouts;
volatile uint32_t czar_diag_acks_received;
volatile uint32_t czar_diag_requests_queued;
volatile uint32_t czar_diag_retry_exhausted;
volatile uint32_t czar_diag_tx_submit_failures;
#if ROBOT_FIRMWARE_ENABLE_SWD_TRACE
volatile MotionTraceRecord motion_trace_log[MOTION_TRACE_CAPACITY];
volatile uint32_t motion_trace_write_index;
#endif

static CzarParser czar_parser;
static uint8_t czar_rx_chunk[CZAR_RX_CHUNK_SIZE];

static RobotMotionBench motion_bench;
#if ROBOT_UART_TRACE_ENABLE && !defined(ROBOT_FIRMWARE_APP_HOST_TEST)
/* Ordinary SRAM, never CCM; DMA owns uart_trace_frame while HAL TX is busy. */
static RobotUartTrace uart_trace;
static uint8_t uart_trace_frame[ROBOT_UART_SNAPSHOT_FRAME_SIZE];
#if ROBOT_UART_SNAPSHOT_ENABLE
static uint32_t uart_trace_last_snapshot_us;
#endif
static uint8_t uart_trace_enabled;

static void FirmwareUartTrace_Init(void)
{
    RobotUartTrace_Init(&uart_trace);
    if ((huart1.Instance != USART1) ||
        (huart1.Init.BaudRate != ROBOT_UART_TRACE_BAUD) ||
        (huart1.Init.Mode != UART_MODE_TX) ||
        (huart1.hdmatx == NULL) ||
        (huart1.hdmatx->Instance != DMA2_Stream7) ||
        (huart1.hdmatx->Init.Channel != DMA_CHANNEL_4)) {
        uart_trace.transport_errors++;
        return;
    }
    uart_trace_enabled = 1U;
    RobotMotionDiagnosticRing_SetObserver(&motion_bench.diagnostic_ring,
        RobotUartTrace_Observe, &uart_trace);
}

static void FirmwareUartTrace_Service(void)
{
    HAL_StatusTypeDef result;
    uint16_t frame_size;
    if (uart_trace_enabled == 0U) return;
    if (huart1.ErrorCode != HAL_UART_ERROR_NONE) {
        uart_trace.transport_errors++;
        uart_trace_enabled = 0U;
        RobotMotionDiagnosticRing_SetObserver(&motion_bench.diagnostic_ring, NULL, NULL);
        return;
    }
    if (HAL_UART_GetState(&huart1) != HAL_UART_STATE_READY) return;
    if (RobotUartTrace_Peek(&uart_trace, uart_trace_frame) != 0U)
        frame_size = ROBOT_UART_TRACE_FRAME_SIZE;
    else if (RobotUartTrace_PeekSnapshot(&uart_trace, uart_trace_frame) != 0U)
        frame_size = ROBOT_UART_SNAPSHOT_FRAME_SIZE;
    else return;
    result = HAL_UART_Transmit_DMA(&huart1, uart_trace_frame, frame_size);
    if (result == HAL_OK) {
        if (frame_size == ROBOT_UART_TRACE_FRAME_SIZE)
            RobotUartTrace_Consume(&uart_trace);
        else
            RobotUartTrace_ConsumeSnapshot(&uart_trace);
    } else if (result != HAL_BUSY) {
        uart_trace.transport_errors++;
        uart_trace_enabled = 0U;
        RobotMotionDiagnosticRing_SetObserver(&motion_bench.diagnostic_ring, NULL, NULL);
    }
}
#endif
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
static RobotWheelEncoder wheel_encoder;
#endif
static RobotServiceTimingProbe service_timing_probe;
static RobotServiceStageTimingProbe service_stage_timing_probe;
static uint32_t service_stage_timing_last_report_us;
static RobotControlScheduler motion_control_scheduler;
static uint8_t motion_scheduler_fault_handled;
static uint32_t motion_scheduler_fault_maintenance_next_us;

#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
static uint8_t host_relay_permit;
static uint8_t host_last_arm_result_reason = 0xFFU;
static uint8_t FirmwareRelayPermitEnable(void *context)
{
  (void)context;
  host_relay_permit = 1U;
  return 1U;
}
static void FirmwareRelayPermitDisable(void *context)
{
  (void)context;
  host_relay_permit = 0U;
}
#else
static void FirmwareDiagnostic_TraceRelayGpio(uint32_t now_us, uint32_t command_id)
{
  uint32_t odr = (GPIOC->ODR & GPIO_PIN_1) ? 1U : 0U;
  uint32_t idr = (GPIOC->IDR & GPIO_PIN_1) ? 1U : 0U;
  uint32_t mode = (GPIOC->MODER >> 2U) & 3U;
  (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
      ROBOT_MOTION_DIAG_EVENT_GPIO_REGISTER_SNAPSHOT,
      ROBOT_MOTION_DIAG_SOURCE_STM32_TIMER_GPIO, 1U, command_id,
      0x0C01, (int32_t)odr, idr, mode);
}

static uint8_t FirmwareRelayPermitEnable(void *context)
{
  (void)context;
  return RobotEstopRelay_RequestPermit(1U, 1U);
}
static void FirmwareRelayPermitDisable(void *context)
{
  (void)context;
  RobotEstopRelay_Disable();
}
#endif

static const RobotRelayPermitOps firmware_relay_permit_ops = {
    FirmwareRelayPermitEnable,
    FirmwareRelayPermitDisable
};
static const RobotRelayPermitPolicy firmware_relay_permit_policy = {
    &firmware_relay_permit_ops,
    NULL
};

/* Initial bench tick profile, based on the 2026-12-17 service timing capture.
 * Re-evaluate under concurrent Android IMU/USB load before physical motion. */
#define MOTION_CONTROL_TICK_PERIOD_US       1000UL
#define MOTION_CONTROL_MAX_LATENESS_US       250UL
#define MOTION_CONTROL_BACKGROUND_GUARD_US   250UL

/*
 * Vacuum-platform traction runtime.
 *
 * Geometry is taken from the physical BB-8H base measurement: 235 mm between
 * drive-wheel axes. Wheel pulse geometry is the documented 720 selected-edge
 * counts/revolution and 191640 um circumference (61 mm nominal wheel).
 *
 * The remaining startup/PI/quiet values below are the existing host-test bench
 * fixture carried into the first supervised bring-up profile. They are NOT
 * production-qualified motor constants. The output driver starts at zero duty.
 */
static RobotMotionController motion_controller;
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
static RobotStm32VacuumPlatformAdapter motion_platform_adapter;
static RobotL298nDrive traction_drive;
static uint32_t motion_diag_last_traction_sample_us;
static uint32_t motion_diag_last_feedback_read_us;
static int32_t motion_diag_previous_target[2] = {0, 0};
static uint8_t motion_diag_previous_target_valid[2] = {0U, 0U};
static uint8_t motion_diag_previous_wheel_mode[2] = {0xFFU, 0xFFU};
static uint8_t motion_diag_previous_controller_state = 0xFFU;
static uint8_t motion_diag_watchdog_logged;
static uint8_t motion_diag_lease_logged;
static int16_t motion_diag_previous_drive_command[2] = {0, 0};
static int8_t motion_diag_previous_prepared_direction[2] = {0, 0};
static uint8_t motion_diag_previous_output_fault;
static uint8_t motion_diag_previous_output_fault_valid;
static uint32_t motion_diag_previous_pwm_ccr[2] = {0xFFFFFFFFUL, 0xFFFFFFFFUL};
static uint32_t motion_diag_previous_pwm_ccer[2] = {0xFFFFFFFFUL, 0xFFFFFFFFUL};
static uint32_t motion_diag_previous_pwm_bdtr[2] = {0xFFFFFFFFUL, 0xFFFFFFFFUL};
static int16_t motion_diag_previous_pi_duty[2] = {INT16_MIN, INT16_MIN};
static int32_t motion_diag_previous_pi_speed[2] = {INT32_MIN, INT32_MIN};
static uint32_t motion_diag_last_wheel_feedback_us;
static const RobotStm32VacuumPlatformAdapterConfig traction_config = {
    .wheel = {
        [ROBOT_WHEEL_ENCODER_LEFT] = {720U, 191640U, 100000U},
        [ROBOT_WHEEL_ENCODER_RIGHT] = {720U, 191640U, 100000U}
    },
    .differential_drive = {
        .track_width_mm = 235U,
        .max_wheel_speed_mm_s = 500,
        .max_pwm_permille = 1000U,
        .kp_q8 = 256U,
        .ki_q8 = 0U,
        .integral_limit_permille = 500,
        .max_update_interval_us = 100000U
    },
    .stop = {
        {720U, 191640U, 10U, 50000U},
        {720U, 191640U, 10U, 50000U}
    },
    .startup = {
        {ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE, 100000U, 50000U},
        {ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE, 100000U, 50000U}
    }
};
#endif /* !ROBOT_FIRMWARE_APP_HOST_TEST: production traction configuration */

static const RobotMotionControllerConfig motion_controller_config = {
    .link_watchdog_timeout_us = 1500000U,
    .stop_timeout_us = 1000000U,
    .max_command_valid_for_ms = 500U,
    .max_abs_linear_velocity_mm_s = 250,
    .max_abs_angular_velocity_mrad_s = 600,
    .preset_forward_velocity_mm_s = 100,
    .preset_reverse_velocity_mm_s = 100,
    .preset_turn_rate_mrad_s = 400,
    .bench_allow_initial_arm_without_stop_proof = 1U
};
static uint8_t czar_tx_buffer[CZAR_RESPONSE_MAX_FRAME_SIZE];
static uint16_t czar_tx_length = 0U;
static uint32_t czar_pending_rx_us = 0U;
static uint32_t czar_tx_session_id = 0U;
static uint32_t czar_tx_sequence = 0U;
static uint32_t czar_tx_last_complete_us = 0U;
static uint8_t czar_tx_retry_count = 0U;
static CzarTxState czar_tx_state = CZAR_TX_IDLE;
static CzarRequest czar_queued_request;
static uint8_t czar_queued_payload[CZAR_MAX_PAYLOAD_SIZE];
static uint32_t czar_queued_rx_us = 0U;
static uint8_t czar_queued_request_valid = 0U;

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
#define LCD_SNAPSHOT_PERIOD_MS 100U
static uint32_t lcd_last_snapshot_ms;
static uint32_t lcd_local_event_id;
static uint8_t lcd_previous_link_state = 0xFFU;
static uint32_t lcd_observed_command_session;
static uint32_t lcd_observed_command_id;
static uint8_t lcd_observed_command_valid;
#endif

static void FirmwareMotionDiagnosticObserver(
    void *context, uint32_t timestamp_us, uint16_t event_code,
    uint8_t event_flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3)
{
    RobotMotionBench *bench = (RobotMotionBench *)context;
    if (bench == NULL)
        return;
    (void)RobotMotionBench_DiagnosticPush(
        bench, timestamp_us, event_code,
        (event_code == ROBOT_MOTION_DIAG_EVENT_STARTUP_OUTPUT_APPLIED) ?
            ROBOT_MOTION_DIAG_SOURCE_L298N_OUTPUT :
        (event_code == ROBOT_MOTION_DIAG_EVENT_TRACTION_FAULT_SNAPSHOT) ?
            ROBOT_MOTION_DIAG_SOURCE_VACUUM_PLATFORM_ADAPTER :
            ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
        event_flags, command_id, arg0, arg1, arg2, arg3);
}

static void FirmwareServiceStageTiming_Record(
    RobotServiceStageId stage, uint32_t started_us)
{
    (void)RobotServiceStageTiming_Record(
        &service_stage_timing_probe, stage,
        (uint32_t)(TIM2->CNT - started_us));
}

static void FirmwareServiceStageTiming_Report(uint32_t now_us)
{
    uint16_t stage;
    if ((uint32_t)(now_us - service_stage_timing_last_report_us) < 1000000UL)
        return;
    service_stage_timing_last_report_us = now_us;
    for (stage = (uint16_t)ROBOT_SERVICE_STAGE_CONTROL_SCHEDULER_BLOCK;
         stage <= (uint16_t)ROBOT_SERVICE_STAGE_COUNT; ++stage)
    {
        RobotServiceStageTimingStats stats;
        if (RobotServiceStageTiming_Take(&service_stage_timing_probe,
                (RobotServiceStageId)stage, &stats) != 0U)
            (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
                ROBOT_MOTION_DIAG_EVENT_SERVICE_STAGE_TIMING,
                ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP, 0U, 0xFFFFFFFFUL,
                (int32_t)stage, (int32_t)stats.last_duration_us,
                stats.max_duration_us, stats.sample_count);
    }
}

static void CZAR_OnFrame(void *context, const CzarRequest *request);
static void CZAR_TxPump(void);
static uint32_t MotionBench_NowUs(void *context);
static uint8_t MotionBench_ScheduleLed(void *context, uint8_t action);
static void LCD_PublishEvent(uint16_t event_type,
                             uint32_t event_id,
                             uint16_t source,
                             uint32_t argument0,
                             uint32_t argument1);
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
static void LCD_ObserveSources(void);
static void MotionDiagnostic_TraceTraction(uint32_t now_us);
#endif

#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
static void LCD_PublishEvent(uint16_t event_type, uint32_t event_id,
                             uint16_t source, uint32_t argument0,
                             uint32_t argument1)
{
  (void)event_type;
  (void)event_id;
  (void)source;
  (void)argument0;
  (void)argument1;
}
#else
static void LCD_PublishEvent(uint16_t event_type,
                             uint32_t event_id,
                             uint16_t source,
                             uint32_t argument0,
                             uint32_t argument1)
{
  LcdDiagnosticEvent event;

  (void)memset(&event, 0, sizeof(event));
  event.timestamp_us = TIM2->CNT;
  event.event_id = (event_id != 0U) ? event_id : ++lcd_local_event_id;
  event.event_type = event_type;
  event.source = source;
  event.argument0 = argument0;
  event.argument1 = argument1;
  (void)LCD_DiagnosticPublishEvent(&event);
}

static void LCD_ObserveSources(void)
{
  uint32_t now_ms = HAL_GetTick();
  LcdDiagnosticSnapshot snapshot;
  RobotMotionDetectorV2Diagnostic detector_diagnostic;
  uint8_t link_state;

  if ((uint32_t)(now_ms - lcd_last_snapshot_ms) < LCD_SNAPSHOT_PERIOD_MS)
    return;

  lcd_last_snapshot_ms = now_ms;
  (void)memset(&snapshot, 0, sizeof(snapshot));

  /* USB configured state is the real CDC link state, not TX-idle state. */
  link_state = (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) ? 1U : 0U;
  snapshot.link_state = link_state;
  snapshot.valid_flags |= LCD_DIAG_VALID_LINK_STATE;

  /*
   * Detector timestamps originate in the Android sensor stream. Use that
   * clock domain for cooldown calculation; never mix it with TIM2/HAL ticks.
   */
  if ((motion_bench.config_active != 0U) &&
      (motion_bench.decoded_batch.record_count != 0U))
  {
    RobotMotionDetectorV2_GetDiagnostic(
        &motion_bench.adaptive_detector,
        motion_bench.decoded_batch.last_event_timestamp_ns,
        &detector_diagnostic);
    snapshot.detector_state = detector_diagnostic.state_flags;
    snapshot.valid_flags |= LCD_DIAG_VALID_DETECTOR_STATE;
  }

  /*
   * RobotControlDispatcher retains the last decoded command, not the command
   * currently being executed. Do not mark active_command_id as valid here.
   */
  snapshot.timestamp_us = TIM2->CNT;
  snapshot.motion_state = (uint16_t)RobotMotionController_GetState(
      &motion_controller);
  snapshot.valid_flags |= LCD_DIAG_VALID_MOTION_STATE;
  snapshot.active_fault_flags =
      RobotMotionController_GetFaultFlags(&motion_controller);
  snapshot.valid_flags |= LCD_DIAG_VALID_ACTIVE_FAULTS;

  if ((lcd_previous_link_state != 0xFFU) &&
      (lcd_previous_link_state != link_state))
  {
    LCD_PublishEvent(link_state ? LCD_DIAG_EVENT_LINK_CONNECTED :
                                  LCD_DIAG_EVENT_LINK_DISCONNECTED,
                     0U, 0U, 0U, 0U);
  }
  lcd_previous_link_state = link_state;

  LCD_DiagnosticPublishSnapshot(&snapshot);
}
#endif /* ROBOT_FIRMWARE_APP_HOST_TEST */

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
#if ROBOT_UART_TRACE_ENABLE && ROBOT_UART_SNAPSHOT_ENABLE
/* UART only: use the traction service's existing coherent pair, no new
 * encoder acquisition, no USB event, no CRC or waiting in this producer. */
static void FirmwareUartTrace_SampleWheels(uint32_t now_us)
{
  const RobotStm32VacuumPlatformAdapter *a = &motion_platform_adapter;
  if ((uart_trace_enabled == 0U) || (a->initialized == 0U) ||
      ((uint32_t)(now_us - uart_trace_last_snapshot_us) < ROBOT_UART_SNAPSHOT_PERIOD_US))
    return;
  uart_trace_last_snapshot_us = now_us;
  RobotUartSnapshot s = {0};
  s.capture_us = now_us;
  s.feedback_us = a->feedback.sampled_at_us;
  s.command_id = motion_bench.control_dispatcher.active_command_id;
  s.fault_flags = RobotMotionController_GetFaultFlags(&motion_controller);
  s.flags = ((uint32_t)(a->feedback.snapshot_valid != 0U)) |
      ((uint32_t)(a->control.target_valid != 0U) << 1) |
      ((uint32_t)(a->control.control_valid != 0U) << 2) |
      ((uint32_t)(a->drive_started != 0U) << 3) |
      ((uint32_t)(a->traction_fault_latched != 0U) << 4) |
      ((uint32_t)(a->output_fault != 0U) << 5) |
      ((uint32_t)(motion_control_scheduler.fault_latched != 0U) << 6) |
      ((uint32_t)(motion_controller.armed != 0U) << 7) |
      ((uint32_t)(a->feedback.active_mask & 3U) << 8) |
      ((uint32_t)(a->feedback.valid_mask & 3U) << 10) |
      ((uint32_t)(a->feedback.control_valid != 0U) << 12) |
      ((uint32_t)(a->feedback.feedback_valid != 0U) << 13);
  for (unsigned i = 0; i < 2U; ++i)
  {
    const RobotWheelSpeedEstimate *e = &a->feedback.wheel[i];
    const RobotAdaptiveWheelDutyState *d = &a->adaptive_duty[i];
    RobotUartWheelSnapshot *w = &s.wheel[i];
    w->target_mm_s = a->control.target_wheel_speed_mm_s[i];
    w->speed_mm_s = e->signed_speed_mm_s;
    w->expected_period_us = RobotAdaptiveWheelDuty_ExpectedPeriodUs(&a->config.wheel[i], w->target_mm_s);
    w->measured_period_us = e->pulse_period_us;
    w->edge_age_us = e->edge_age_us;
    w->pulse_count = e->pulse_count;
    w->startup_baseline = a->config.startup[i].startup_duty_permille;
    w->mode = (uint8_t)a->wheel_mode[i];
    w->startup_status = (uint8_t)a->startup_acquisition[i].status;
    w->feedback_status = (uint8_t)e->status;
    w->correction_kind = d->last_correction_kind;
    w->correction_delta = d->last_correction_delta_permille;
    w->correction_us = d->last_correction_timestamp_us;
    w->normal_up = d->normal_up_count;
    w->normal_down = d->normal_down_count;
    w->recovery = d->recovery_count;
    if ((a->control.target_valid != 0U) && (w->target_mm_s != 0))
    {
      if (a->wheel_mode[i] == WHEEL_CONTROL_STARTUP)
      {
        uint16_t duty = (a->startup_acquisition[i].status == ROBOT_WHEEL_STARTUP_IDLE) ?
            w->startup_baseline : a->startup_acquisition[i].current_duty_permille;
        w->requested_duty = (w->target_mm_s < 0) ? -(int16_t)duty : (int16_t)duty;
      }
      else if (a->wheel_mode[i] == WHEEL_CONTROL_CLOSED_LOOP)
        w->requested_duty = a->control.wheel_duty_permille[i];
    }
    if ((a->drive != NULL) && (a->drive->started != 0U))
    {
      TIM_HandleTypeDef *timer = (i == 0U) ? a->drive->left_timer : a->drive->right_timer;
      uint32_t channel = (i == 0U) ? a->drive->left_channel : a->drive->right_channel;
      w->applied_duty = (i == 0U) ? a->drive->left_command_permille : a->drive->right_command_permille;
      if ((timer != NULL) && (timer->Instance != NULL))
      {
        w->ccr = __HAL_TIM_GET_COMPARE(timer, channel);
        w->arr = timer->Instance->ARR;
      }
    }
  }
  RobotUartTrace_OfferSnapshot(&uart_trace, &s);
}
#endif
static void MotionDiagnostic_TraceTraction(uint32_t now_us)
{
  uint8_t wheel;
  uint8_t log_wheel_feedback;
#if ROBOT_UART_TRACE_ENABLE && ROBOT_UART_SNAPSHOT_ENABLE
  FirmwareUartTrace_SampleWheels(now_us);
#endif
  if ((motion_platform_adapter.initialized == 0U) ||
      ((uint32_t)(now_us - motion_diag_last_traction_sample_us) < 100000UL))
    return;
  motion_diag_last_traction_sample_us = now_us;
  log_wheel_feedback =
      ((uint32_t)(now_us - motion_diag_last_wheel_feedback_us) >= 500000UL) ? 1U : 0U;

  if ((uint32_t)(now_us - motion_diag_last_feedback_read_us) >= 500000UL)
  {
    (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
        ROBOT_MOTION_DIAG_EVENT_FEEDBACK_READ,
        ROBOT_MOTION_DIAG_SOURCE_VACUUM_PLATFORM_ADAPTER, 2U,
        motion_bench.control_dispatcher.active_command_id,
        motion_platform_adapter.feedback.snapshot_valid,
        motion_platform_adapter.feedback.feedback_valid, 0xFFFFFFFFUL,
        RobotMotionController_GetFaultFlags(&motion_controller));
    motion_diag_last_feedback_read_us = now_us;
  }
  if (motion_diag_previous_output_fault_valid == 0U)
  {
    motion_diag_previous_output_fault = motion_platform_adapter.output_fault;
    motion_diag_previous_output_fault_valid = 1U;
    if (motion_platform_adapter.output_fault != 0U)
      (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
          ROBOT_MOTION_DIAG_EVENT_OUTPUT_FAULT,
          ROBOT_MOTION_DIAG_SOURCE_L298N_OUTPUT, 2U,
          motion_bench.control_dispatcher.active_command_id,
          (int32_t)motion_platform_adapter.output_fault, 0xFFFFFFFFUL,
          motion_platform_adapter.output_fault,
          motion_platform_adapter.traction_fault_latched);
  }
  else if ((motion_platform_adapter.output_fault != 0U) &&
           (motion_diag_previous_output_fault != motion_platform_adapter.output_fault))
  {
    (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
        ROBOT_MOTION_DIAG_EVENT_OUTPUT_FAULT,
        ROBOT_MOTION_DIAG_SOURCE_L298N_OUTPUT, 2U,
        motion_bench.control_dispatcher.active_command_id,
        (int32_t)motion_platform_adapter.output_fault, 0xFFFFFFFFUL,
        motion_platform_adapter.output_fault,
        motion_platform_adapter.traction_fault_latched);
    motion_diag_previous_output_fault = motion_platform_adapter.output_fault;
  }

  for (wheel = 0U; wheel < 2U; wheel++)
  {
    const RobotWheelSpeedEstimate *estimate = &motion_platform_adapter.feedback.wheel[wheel];
    WheelControlMode mode = motion_platform_adapter.wheel_mode[wheel];
    int16_t pi_duty = motion_platform_adapter.control.wheel_duty_permille[wheel];
    if (log_wheel_feedback != 0U)
      (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
          ROBOT_MOTION_DIAG_EVENT_WHEEL_FEEDBACK, ROBOT_MOTION_DIAG_SOURCE_WHEEL_ENCODER,
          (estimate->status == ROBOT_WHEEL_SPEED_VALID) ? 0U : 2U,
          motion_bench.control_dispatcher.active_command_id, (int32_t)wheel,
          estimate->signed_speed_mm_s, estimate->pulse_count, estimate->edge_age_us / 1000U);

    if (motion_diag_previous_wheel_mode[wheel] != (uint8_t)mode)
    {
      (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
          ROBOT_MOTION_DIAG_EVENT_WHEEL_CONTROL_MODE,
          ROBOT_MOTION_DIAG_SOURCE_VACUUM_PLATFORM_ADAPTER, 0U,
          motion_bench.control_dispatcher.active_command_id, (int32_t)wheel,
          (int32_t)mode, (estimate->status == ROBOT_WHEEL_SPEED_VALID) ? 1U : 0U,
          (uint32_t)motion_platform_adapter.startup_acquisition[wheel].status);
      motion_diag_previous_wheel_mode[wheel] = (uint8_t)mode;
    }
    if (motion_platform_adapter.control.target_valid != 0U)
    {
      int32_t target = motion_platform_adapter.control.target_wheel_speed_mm_s[wheel];
      if ((motion_diag_previous_target_valid[wheel] == 0U) ||
          (motion_diag_previous_target[wheel] != target))
      {
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
            ROBOT_MOTION_DIAG_EVENT_WHEEL_TARGET,
            ROBOT_MOTION_DIAG_SOURCE_VACUUM_PLATFORM_ADAPTER, 0U,
            motion_bench.control_dispatcher.active_command_id, (int32_t)wheel,
            target, (uint32_t)(int32_t)pi_duty,
            motion_platform_adapter.control.control_valid);
        motion_diag_previous_target[wheel] = target;
        motion_diag_previous_target_valid[wheel] = 1U;
      }
      if ((motion_diag_previous_pi_duty[wheel] != pi_duty) ||
          (motion_diag_previous_pi_speed[wheel] != estimate->signed_speed_mm_s))
      {
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
            ROBOT_MOTION_DIAG_EVENT_PI_OUTPUT, ROBOT_MOTION_DIAG_SOURCE_WHEEL_ESTIMATOR_PI,
            ((mode == WHEEL_CONTROL_CLOSED_LOOP) &&
             (estimate->status == ROBOT_WHEEL_SPEED_VALID)) ? 0U : 2U,
            motion_bench.control_dispatcher.active_command_id, (int32_t)wheel,
            estimate->signed_speed_mm_s, (uint32_t)(int32_t)pi_duty,
            (uint32_t)(now_us - motion_platform_adapter.last_pi_update_us));
        motion_diag_previous_pi_duty[wheel] = pi_duty;
        motion_diag_previous_pi_speed[wheel] = estimate->signed_speed_mm_s;
      }
    }
    else
    {
      motion_diag_previous_target_valid[wheel] = 0U;
      motion_diag_previous_pi_duty[wheel] = INT16_MIN;
      motion_diag_previous_pi_speed[wheel] = INT32_MIN;
    }
    if ((motion_platform_adapter.drive != NULL) &&
        (motion_platform_adapter.drive->started != 0U))
    {
      TIM_HandleTypeDef *timer = (wheel == 0U) ?
          motion_platform_adapter.drive->left_timer : motion_platform_adapter.drive->right_timer;
      uint32_t channel = (wheel == 0U) ?
          motion_platform_adapter.drive->left_channel : motion_platform_adapter.drive->right_channel;
      if ((timer != NULL) && (timer->Instance != NULL))
      {
        uint32_t ccr = __HAL_TIM_GET_COMPARE(timer, channel);
        uint32_t ccer = timer->Instance->CCER;
        uint32_t bdtr = timer->Instance->BDTR;
        int16_t command = (wheel == 0U) ?
            motion_platform_adapter.drive->left_command_permille :
            motion_platform_adapter.drive->right_command_permille;
        int8_t prepared = (wheel == 0U) ?
            motion_platform_adapter.drive->left_prepared_direction :
            motion_platform_adapter.drive->right_prepared_direction;
        if (motion_diag_previous_prepared_direction[wheel] != prepared)
        {
          (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
              ROBOT_MOTION_DIAG_EVENT_DIRECTION_PREPARE, ROBOT_MOTION_DIAG_SOURCE_L298N_OUTPUT,
              2U, motion_bench.control_dispatcher.active_command_id, (int32_t)wheel,
              prepared, 0xFFFFFFFFUL, 0xFFFFFFFFUL);
          motion_diag_previous_prepared_direction[wheel] = prepared;
        }
        if (motion_diag_previous_drive_command[wheel] != command)
        {
          (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
              ROBOT_MOTION_DIAG_EVENT_SET_WHEEL_RESULT, ROBOT_MOTION_DIAG_SOURCE_L298N_OUTPUT,
              2U, motion_bench.control_dispatcher.active_command_id, (int32_t)wheel,
              command, 0xFFFFFFFFUL, ccr);
          motion_diag_previous_drive_command[wheel] = command;
        }
        if ((motion_diag_previous_pwm_ccr[wheel] != ccr) ||
            (motion_diag_previous_pwm_ccer[wheel] != ccer) ||
            (motion_diag_previous_pwm_bdtr[wheel] != bdtr))
        {
          (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
              ROBOT_MOTION_DIAG_EVENT_PWM_REGISTER_SNAPSHOT,
              ROBOT_MOTION_DIAG_SOURCE_STM32_TIMER_GPIO, 1U,
              motion_bench.control_dispatcher.active_command_id,
              (int32_t)(((uint32_t)wheel << 16U) | (channel & 0xFFFFU)),
              (int32_t)ccr, ccer, bdtr);
          motion_diag_previous_pwm_ccr[wheel] = ccr;
          motion_diag_previous_pwm_ccer[wheel] = ccer;
          motion_diag_previous_pwm_bdtr[wheel] = bdtr;
        }
      }
    }
  }
  if (log_wheel_feedback != 0U)
    motion_diag_last_wheel_feedback_us = now_us;
}
#endif

static uint32_t MotionBench_NowUs(void *context)
{
  (void)context;
  return TIM2->CNT;
}

static uint8_t MotionBench_ScheduleLed(void *context, uint8_t action)
{
  (void)context;
#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
  (void)action;
  return 0U;
#else
  return RobotMotionLed_Schedule(action, TIM2->CNT);
#endif
}

static void MotionBench_TraceDetector(void *context,
                                      uint16_t event_code,
                                      uint32_t message_id,
                                      uint32_t sample_sequence,
                                      uint16_t sensor_id)
{
  (void)context;
#if ROBOT_FIRMWARE_ENABLE_SWD_TRACE
  {
    uint32_t slot = motion_trace_write_index % MOTION_TRACE_CAPACITY;
    motion_trace_write_index++;
    motion_trace_log[slot].timestamp_us = TIM2->CNT;
    motion_trace_log[slot].batch_message_id = message_id;
    motion_trace_log[slot].sample_sequence = sample_sequence;
    motion_trace_log[slot].event_code = event_code;
    motion_trace_log[slot].sensor_id = sensor_id;
  }
#else
  (void)message_id;
  (void)sample_sequence;
#endif

  if (event_code == ROBOT_MOTION_TRACE_TRIGGER_MARKED)
  {
    LCD_PublishEvent(LCD_DIAG_EVENT_TRIGGER, 0U, sensor_id,
                     sample_sequence,
                     motion_bench.adaptive_detector.pending_candidate_mask);
  }
  else if ((event_code == ROBOT_MOTION_TRACE_CLASSIFICATION_DONE) &&
           (motion_bench.adaptive_detector.detector_latched != 0U))
  {
    LCD_PublishEvent(LCD_DIAG_EVENT_LATCH, 0U, sensor_id,
                     sample_sequence,
                     motion_bench.adaptive_detector.latched_event_type);
  }
}

static void MotionBench_TraceFeedback(uint16_t event_code)
{
#if ROBOT_FIRMWARE_ENABLE_SWD_TRACE
  uint32_t slot;
  if (motion_bench.last_detector_batch_message_id == 0U) return;
  slot = motion_trace_write_index % MOTION_TRACE_CAPACITY;
  motion_trace_write_index++;
  motion_trace_log[slot].timestamp_us = TIM2->CNT;
  motion_trace_log[slot].batch_message_id = motion_bench.last_detector_batch_message_id;
  motion_trace_log[slot].sample_sequence = motion_bench.last_detector_trigger_sample_sequence;
  motion_trace_log[slot].event_code = event_code;
  motion_trace_log[slot].sensor_id = motion_bench.last_detector_trigger_sensor_id;
#else
  (void)event_code;
#endif
}

static void CZAR_Trace(uint16_t event_code, uint32_t session_id,
                       uint32_t sequence, uint8_t attempt)
{
#if ROBOT_FIRMWARE_ENABLE_SWD_TRACE
  uint32_t slot = czar_trace_write_index % CZAR_TRACE_CAPACITY;
  czar_trace_write_index++;
  czar_trace_log[slot].timestamp_us = TIM2->CNT;
  czar_trace_log[slot].session_id = session_id;
  czar_trace_log[slot].sequence = sequence;
  czar_trace_log[slot].event_code = event_code;
  czar_trace_log[slot].attempt = attempt;
  czar_trace_log[slot].reserved = 0U;
#else
  (void)event_code;
  (void)session_id;
  (void)sequence;
  (void)attempt;
#endif
}

static uint8_t CZAR_IsResponseAck(const CzarRequest *request)
{
  static const uint8_t ack_payload[4] = {0xFFU, 0x41U, 0x43U, 0x4BU};

  return ((request != NULL) &&
          (request->type == CZAR_TYPE_REQUEST) &&
          (request->payload_len == sizeof(ack_payload)) &&
          (request->payload != NULL) &&
          (memcmp(request->payload, ack_payload, sizeof(ack_payload)) == 0)) ? 1U : 0U;
}

static uint8_t CZAR_QueueRequest(const CzarRequest *request,
                                    uint32_t rx_timestamp_us)
{
  if ((request == NULL) ||
      (request->payload_len > CZAR_MAX_PAYLOAD_SIZE) ||
      ((request->payload_len > 0U) && (request->payload == NULL)) ||
      (czar_queued_request_valid != 0U))
  {
    return 0U;
  }

  czar_queued_request = *request;
  if (request->payload_len > 0U)
  {
    (void)memcpy(czar_queued_payload, request->payload, request->payload_len);
    czar_queued_request.payload = czar_queued_payload;
  }
  else
  {
    czar_queued_request.payload = NULL;
  }
  czar_queued_rx_us = rx_timestamp_us;
  czar_queued_request_valid = 1U;
  czar_diag_requests_queued++;
  CZAR_Trace(CZAR_TRACE_REQUEST_QUEUED_WAIT_ACK,
             request->session_id,
             request->sequence,
             czar_tx_retry_count);
  return 1U;
}

static void CZAR_PromoteQueuedRequest(void)
{
  if ((czar_tx_state != CZAR_TX_IDLE) ||
      (czar_queued_request_valid == 0U))
  {
    return;
  }

  if (RobotMotionBench_Accept(&motion_bench,
                              &czar_queued_request,
                              czar_queued_rx_us) == 0U)
  {
    czar_diag_requests_rejected_busy++;
    CZAR_Trace(CZAR_TRACE_REQUEST_REJECTED_BUSY,
               czar_queued_request.session_id,
               czar_queued_request.sequence,
               0U);
    czar_queued_request_valid = 0U;
    return;
  }

  czar_pending_rx_us = czar_queued_rx_us;
  czar_tx_session_id = czar_queued_request.session_id;
  czar_tx_sequence = czar_queued_request.sequence;
  czar_tx_retry_count = 0U;
  czar_tx_state = CZAR_TX_PENDING;
  czar_queued_request_valid = 0U;
  czar_diag_requests_accepted++;
  CZAR_Trace(CZAR_TRACE_REQUEST_ACCEPTED,
             czar_tx_session_id,
             czar_tx_sequence,
             0U);
}

static void CZAR_OnFrame(void *context, const CzarRequest *request)
{
  uint32_t rx_timestamp_us = TIM2->CNT;

  (void)context;
  if (request == NULL)
  {
    return;
  }

  /* ACK is a reserved REQUEST payload and must never reach RobotMotionBench. */
  if (CZAR_IsResponseAck(request) != 0U)
  {
    if ((request->status == CZAR_STATUS_OK) &&
        ((czar_tx_state == CZAR_TX_IN_FLIGHT) ||
         (czar_tx_state == CZAR_TX_WAIT_ACK) ||
         (czar_tx_state == CZAR_TX_RETRY_PENDING)) &&
        (request->session_id == czar_tx_session_id) &&
        (request->sequence == czar_tx_sequence))
    {
      /* A valid ACK proves the matching IN response reached the host. */
      if (czar_tx_state == CZAR_TX_IN_FLIGHT)
      {
        czar_diag_responses_tx_complete++;
        CZAR_Trace(CZAR_TRACE_RESPONSE_TX_COMPLETE,
                   czar_tx_session_id,
                   czar_tx_sequence,
                   czar_tx_retry_count);
      }
      czar_diag_acks_received++;
      CZAR_Trace(CZAR_TRACE_ACK_RECEIVED,
                 czar_tx_session_id,
                 czar_tx_sequence,
                 czar_tx_retry_count);
      RobotMotionBench_Complete(&motion_bench);
      czar_tx_state = CZAR_TX_IDLE;
      czar_tx_length = 0U;
      czar_tx_retry_count = 0U;
    }
    else
    {
      CZAR_Trace(CZAR_TRACE_ACK_STALE,
                 request->session_id,
                 request->sequence,
                 czar_tx_retry_count);
    }
    return;
  }

  /* Keep the queued request as the sole next transaction, including when
   * ACK and another REQUEST are parsed from one CDC_Read() chunk. */
  if ((czar_tx_state == CZAR_TX_IDLE) && (czar_queued_request_valid != 0U))
  {
    if ((request->session_id == czar_queued_request.session_id) &&
        (request->sequence == czar_queued_request.sequence))
    {
      CZAR_Trace(CZAR_TRACE_DUPLICATE_REQUEST,
                 request->session_id,
                 request->sequence,
                 0U);
    }
    else
    {
      czar_diag_requests_rejected_busy++;
      CZAR_Trace(CZAR_TRACE_REQUEST_REJECTED_BUSY,
                 request->session_id,
                 request->sequence,
                 0U);
    }
    return;
  }

  if (czar_tx_state != CZAR_TX_IDLE)
  {
    if ((request->session_id == czar_tx_session_id) &&
        (request->sequence == czar_tx_sequence))
    {
      /* Duplicate request: replay cached RESPONSE after the current IN is free. */
      CZAR_Trace(CZAR_TRACE_DUPLICATE_REQUEST,
                 czar_tx_session_id,
                 czar_tx_sequence,
                 czar_tx_retry_count);
      if (czar_tx_state == CZAR_TX_WAIT_ACK)
      {
        czar_tx_state = CZAR_TX_RETRY_PENDING;
      }
      return;
    }

    /* Do not infer an ACK from a later request. Preserve both transactions. */
    if (CZAR_QueueRequest(request, rx_timestamp_us) == 0U)
    {
      czar_diag_requests_rejected_busy++;
      CZAR_Trace(CZAR_TRACE_REQUEST_REJECTED_BUSY,
                 request->session_id,
                 request->sequence,
                 czar_tx_retry_count);
    }
    return;
  }

  if (RobotMotionBench_Accept(&motion_bench, request, rx_timestamp_us) == 0U)
  {
    czar_diag_requests_rejected_busy++;
    CZAR_Trace(CZAR_TRACE_REQUEST_REJECTED_BUSY,
               request->session_id,
               request->sequence,
               0U);
    return;
  }

  /* Accept() owns a byte-for-byte copy before the CZAR parser callback returns. */
  czar_pending_rx_us = rx_timestamp_us;
  czar_tx_session_id = request->session_id;
  czar_tx_sequence = request->sequence;
  czar_tx_retry_count = 0U;
  czar_tx_state = CZAR_TX_PENDING;
  czar_diag_requests_accepted++;
  CZAR_Trace(CZAR_TRACE_REQUEST_ACCEPTED,
             czar_tx_session_id,
             czar_tx_sequence,
             0U);
}

static void CZAR_TxPump(void)
{
  const CzarRequest *response_request;
  const uint8_t *response_payload;
  uint16_t response_payload_len;
  uint32_t tx_timestamp_us;
  uint32_t now_us;
  uint8_t result;

  now_us = TIM2->CNT;
  CZAR_PromoteQueuedRequest();

  if (czar_tx_state == CZAR_TX_IN_FLIGHT)
  {
    if (CDC_TxReady() == 0U)
    {
      return;
    }

    /* CDC_TxReady is asserted by the IN transfer-complete path. */
    MotionBench_TraceFeedback(MOTION_TRACE_FEEDBACK_TX_COMPLETE);
    czar_tx_last_complete_us = now_us;
    czar_tx_state = CZAR_TX_WAIT_ACK;
    czar_diag_responses_tx_complete++;
    CZAR_Trace(CZAR_TRACE_RESPONSE_TX_COMPLETE,
               czar_tx_session_id,
               czar_tx_sequence,
               czar_tx_retry_count);
  }

  if (czar_tx_state == CZAR_TX_WAIT_ACK)
  {
    if ((uint32_t)(now_us - czar_tx_last_complete_us) < CZAR_ACK_TIMEOUT_US)
    {
      return;
    }

    czar_diag_ack_timeouts++;
    CZAR_Trace(CZAR_TRACE_ACK_TIMEOUT,
               czar_tx_session_id,
               czar_tx_sequence,
               czar_tx_retry_count);

    if (czar_tx_retry_count < CZAR_RESPONSE_MAX_RETRIES)
    {
      czar_tx_state = CZAR_TX_RETRY_PENDING;
    }
    else
    {
      czar_diag_retry_exhausted++;
      CZAR_Trace(CZAR_TRACE_RETRY_EXHAUSTED,
                 czar_tx_session_id,
                 czar_tx_sequence,
                 czar_tx_retry_count);
      RobotMotionBench_Complete(&motion_bench);
      czar_tx_state = CZAR_TX_IDLE;
      czar_tx_length = 0U;
      czar_tx_retry_count = 0U;
      return;
    }
  }

  if (czar_tx_state == CZAR_TX_RETRY_PENDING)
  {
    if (CDC_TxReady() == 0U)
    {
      return;
    }

    /* czar_tx_buffer is immutable until ACK or retry exhaustion. */
    result = CDC_Transmit_FS(czar_tx_buffer, czar_tx_length);
    if (result == USBD_OK)
    {
      czar_tx_retry_count++;
      czar_diag_response_retries++;
      czar_tx_state = CZAR_TX_IN_FLIGHT;
      czar_diag_responses_submitted++;
      CZAR_Trace(CZAR_TRACE_RESPONSE_RETRY_SUBMITTED,
                 czar_tx_session_id,
                 czar_tx_sequence,
                 czar_tx_retry_count);
      MotionBench_TraceFeedback(MOTION_TRACE_FEEDBACK_TX_RETRY_SUBMITTED);
    }
    else if (result != USBD_BUSY)
    {
      czar_diag_tx_submit_failures++;
      CZAR_Trace(CZAR_TRACE_TX_SUBMIT_FAILURE,
                 czar_tx_session_id,
                 czar_tx_sequence,
                 czar_tx_retry_count);
    }
    return;
  }

  if (czar_tx_state != CZAR_TX_PENDING)
  {
    return;
  }

  /* Decode and analyze once in main context; never run detector work in USB ISR/callback. */
  if (RobotMotionBench_IsProcessed(&motion_bench) == 0U)
  {
    /*
     * IMU classification is main-loop work, not USB-IRQ work. Defer only
     * IMU batches when the motion scheduler has consumed its background
     * slack; command/control request processing remains independent.
     */
    if ((motion_bench.request.status == CZAR_STATUS_OK) &&
        (motion_bench.request_payload_len >= 2U) &&
        (motion_bench.request_payload[0] == ROBOT_MOTION_SCHEMA_VERSION) &&
        (motion_bench.request_payload[1] == ROBOT_MOTION_TYPE_IMU_BATCH) &&
        (RobotControlScheduler_HasBackgroundBudget(
             &motion_control_scheduler, TIM2->CNT,
             MOTION_CONTROL_BACKGROUND_GUARD_US) == 0U))
      return;

    uint8_t detector_was_latched =
        motion_bench.adaptive_detector.detector_latched;

    if (RobotMotionBench_ProcessWithTrace(&motion_bench,
                                 MotionBench_NowUs,
                                 MotionBench_ScheduleLed,
                                 NULL,
                                 MotionBench_TraceDetector,
                                 NULL) == 0U)
    {
      czar_diag_tx_submit_failures++;
      CZAR_Trace(CZAR_TRACE_TX_SUBMIT_FAILURE,
                 czar_tx_session_id,
                 czar_tx_sequence,
                 0U);
      RobotMotionBench_Complete(&motion_bench);
      czar_tx_state = CZAR_TX_IDLE;
      return;
    }

    /*
     * Re-arm is meaningful only on a decoded IMU batch. A configuration
     * command resets the detector too, but that is not a detector REARM.
     */
    if ((motion_bench.request_payload_len >= 2U) &&
        (motion_bench.request_payload[0] == ROBOT_MOTION_SCHEMA_VERSION) &&
        (motion_bench.request_payload[1] == ROBOT_MOTION_TYPE_IMU_BATCH) &&
        (detector_was_latched != 0U) &&
        (motion_bench.adaptive_detector.detector_latched == 0U))
    {
      LCD_PublishEvent(LCD_DIAG_EVENT_REARM,
                       0U,
                       motion_bench.last_detector_trigger_sensor_id,
                       motion_bench.last_detector_trigger_sample_sequence,
                       motion_bench.adaptive_detector.rearm_count);
    }

    /*
     * A command event is published only from the dispatcher's decoded result.
     * Accepting a CZAR frame alone is not evidence that it carried a command.
     */
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    if ((motion_bench.control_dispatcher.last_command_valid != 0U) &&
        ((lcd_observed_command_valid == 0U) ||
         (lcd_observed_command_session !=
              motion_bench.control_dispatcher.session_id) ||
         (lcd_observed_command_id !=
              motion_bench.control_dispatcher.last_command_id)))
    {
      uint16_t event_type =
          (motion_bench.control_dispatcher.last_command_result ==
           ROBOT_CONTROL_COMMAND_RESULT_ACCEPTED) ?
          LCD_DIAG_EVENT_COMMAND_ACCEPTED : LCD_DIAG_EVENT_COMMAND_REJECTED;

      LCD_PublishEvent(event_type, 0U, 0U,
                       motion_bench.control_dispatcher.last_command_id,
                       motion_bench.control_dispatcher.last_command_result);
      lcd_observed_command_session =
          motion_bench.control_dispatcher.session_id;
      lcd_observed_command_id =
          motion_bench.control_dispatcher.last_command_id;
      lcd_observed_command_valid = 1U;
    }
#endif
  }

  if (CDC_TxReady() == 0U)
  {
    return;
  }

  if (RobotMotionBench_GetResponse(&motion_bench,
                                   &response_request,
                                   &response_payload,
                                   &response_payload_len) == 0U)
  {
    czar_diag_tx_submit_failures++;
    CZAR_Trace(CZAR_TRACE_TX_SUBMIT_FAILURE,
               czar_tx_session_id,
               czar_tx_sequence,
               0U);
    RobotMotionBench_Complete(&motion_bench);
    czar_tx_state = CZAR_TX_IDLE;
    return;
  }

  tx_timestamp_us = TIM2->CNT;
  czar_tx_length = (uint16_t)Czar_BuildResponse(
      czar_tx_buffer,
      sizeof(czar_tx_buffer),
      response_request,
      czar_pending_rx_us,
      tx_timestamp_us,
      response_payload,
      response_payload_len);

  if (czar_tx_length == 0U)
  {
    czar_diag_tx_submit_failures++;
    CZAR_Trace(CZAR_TRACE_TX_SUBMIT_FAILURE,
               czar_tx_session_id,
               czar_tx_sequence,
               0U);
    RobotMotionBench_Complete(&motion_bench);
    czar_tx_state = CZAR_TX_IDLE;
    return;
  }

  result = CDC_Transmit_FS(czar_tx_buffer, czar_tx_length);
  if (result == USBD_OK)
  {
    czar_tx_state = CZAR_TX_IN_FLIGHT;
    czar_diag_responses_submitted++;
    CZAR_Trace(CZAR_TRACE_RESPONSE_SUBMITTED,
               czar_tx_session_id,
               czar_tx_sequence,
               0U);
    MotionBench_TraceFeedback(MOTION_TRACE_FEEDBACK_TX_SUBMITTED);
  }
  else if (result != USBD_BUSY)
  {
    czar_diag_tx_submit_failures++;
    CZAR_Trace(CZAR_TRACE_TX_SUBMIT_FAILURE,
               czar_tx_session_id,
               czar_tx_sequence,
               0U);
  }
}

uint8_t RobotFirmwareApp_GetServiceTimingSnapshot(
    RobotServiceTimingProbeSnapshot *out_snapshot)
{
  return RobotServiceTimingProbe_GetSnapshot(&service_timing_probe,
                                             out_snapshot);
}

uint8_t RobotFirmwareApp_ResetServiceTimingSnapshot(void)
{
  return RobotServiceTimingProbe_Reset(&service_timing_probe);
}

static void FirmwareMotionSchedulerFaultStopMaintenance(void)
{
    uint32_t now_us;
    uint32_t started_us;
    uint32_t stage_started_us;

    if ((motion_control_scheduler.fault_latched == 0U) ||
        (motion_scheduler_fault_handled == 0U))
        return;
    now_us = TIM2->CNT;
    if ((int32_t)(now_us - motion_scheduler_fault_maintenance_next_us) < 0)
        return;

    /* Cooperative stop-only service: no motion tick, no ARM, no rearm. */
    motion_scheduler_fault_maintenance_next_us =
        now_us + MOTION_CONTROL_TICK_PERIOD_US;
    started_us = now_us;

    if (RobotControlDispatcher_TakeSessionChange(
            &motion_bench.control_dispatcher) != 0U)
    {
        RobotMotionController_StopForSessionChange(&motion_controller, now_us);
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
        (void)RobotStm32VacuumPlatformAdapter_ResetStartupDutyPermille(&motion_platform_adapter);
#endif
    }

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    if (motion_platform_adapter.initialized != 0U)
    {
        stage_started_us = TIM2->CNT;
        (void)RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
            &motion_platform_adapter);
        FirmwareServiceStageTiming_Record(
            ROBOT_SERVICE_STAGE_ENCODER_FEEDBACK_UPDATE, stage_started_us);
    }
#endif
    stage_started_us = TIM2->CNT;
    RobotMotionController_Step(&motion_controller, stage_started_us);
    FirmwareServiceStageTiming_Record(
        ROBOT_SERVICE_STAGE_MOTION_CONTROLLER_STEP, stage_started_us);
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    if ((motion_platform_adapter.initialized != 0U) &&
        (motion_platform_adapter.drive_started != 0U) &&
        (motion_platform_adapter.control.target_valid != 0U))
    {
        stage_started_us = TIM2->CNT;
        (void)RobotStm32VacuumPlatformAdapter_Service(&motion_platform_adapter);
        FirmwareServiceStageTiming_Record(
            ROBOT_SERVICE_STAGE_TRACTION_ADAPTER_SERVICE, stage_started_us);
        MotionDiagnostic_TraceTraction(TIM2->CNT);
    }
#endif
    if (RobotMotionController_GetState(&motion_controller) ==
        ROBOT_MOTION_CONTROLLER_FAULT)
        (void)RobotRelayPermitPolicy_Apply(
            &firmware_relay_permit_policy, ROBOT_RELAY_POLICY_FAULT);

    FirmwareServiceStageTiming_Record(
        ROBOT_SERVICE_STAGE_SCHEDULER_FAULT_STOP_SERVICE, started_us);
}

static uint8_t FirmwareBenchControl(
    void *context, uint8_t operation, uint32_t now_us,
    uint8_t *out_state, uint8_t *out_reason,
    uint8_t *out_armed, uint32_t *out_fault_flags)
{
    RobotMotionController *controller = (RobotMotionController *)context;
    RobotMotionArmReason reason = ROBOT_MOTION_ARM_REASON_NONE;
    uint8_t accepted = 0U;
    uint32_t request_id = 0U;
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    LcdDiagnosticEvent lcd_event;
    if (motion_bench.request_payload_len >= 20U)
        request_id = (uint32_t)motion_bench.request_payload[12U] |
                     ((uint32_t)motion_bench.request_payload[13U] << 8) |
                     ((uint32_t)motion_bench.request_payload[14U] << 16) |
                     ((uint32_t)motion_bench.request_payload[15U] << 24);
#endif

    (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
        (operation == 1U) ? ROBOT_MOTION_DIAG_EVENT_ARM_REQUEST :
                            ROBOT_MOTION_DIAG_EVENT_DISARM_REQUEST,
        ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
        ((controller != NULL) && (controller->initialized != 0U)) ? 0U : 2U,
        request_id, (int32_t)operation,
        (controller != NULL) ? (int32_t)RobotMotionController_GetState(controller) : -1,
        (controller != NULL) ? (uint32_t)controller->armed : 0xFFFFFFFFUL,
        (controller != NULL) ? RobotMotionController_GetFaultFlags(controller) : 0xFFFFFFFFUL);

    /* Make attempts to ARM after the scheduler has latched observable. */
    if ((operation == 1U) && (motion_control_scheduler.fault_latched != 0U))
    {
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
            ROBOT_MOTION_DIAG_EVENT_SCHEDULER_REARM_ATTEMPT,
            ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP, 0U, request_id,
            controller != NULL ? (int32_t)RobotMotionController_GetState(controller) : -1,
            controller != NULL ? controller->armed : 0xFFFFFFFFU,
            motion_control_scheduler.missed_deadline_count,
            motion_control_scheduler.execution_overrun_count);
    }

    if ((controller == NULL) || (controller->initialized == 0U))
    {
        if (out_reason != NULL)
            *out_reason = (uint8_t)ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED;
        if (out_state != NULL)
            *out_state = (uint8_t)ROBOT_MOTION_CONTROLLER_FAULT;
        if (out_armed != NULL)
            *out_armed = 0U;
        if (out_fault_flags != NULL)
            *out_fault_flags = 0x80000000UL;
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
        (void)memset(&lcd_event, 0, sizeof(lcd_event));
        lcd_event.event_type = LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED;
        lcd_event.source = operation;
        lcd_event.argument0 = request_id;
        lcd_event.argument1 = (uint32_t)ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED;
        lcd_event.argument2 = 0x80000000UL;
        LCD_DiagnosticPublishEvent(&lcd_event);
#endif
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
            (operation == 1U) ? ROBOT_MOTION_DIAG_EVENT_ARM_RESULT :
                                ROBOT_MOTION_DIAG_EVENT_DISARM_RESULT,
            ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER, 2U, request_id,
            0, (int32_t)ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED,
            0xFFFFFFFFUL, 0x80000000UL);
#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
        if (operation == 1U) host_last_arm_result_reason =
            (uint8_t)ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED;
#endif
        return 0U;
    }

    if (operation == 1U) /* ARM */
    {
        if (motion_control_scheduler.fault_latched != 0U)
        {
            reason = ROBOT_MOTION_ARM_REASON_FAULT_LATCHED;
            accepted = 0U;
        }
        else
        {
            accepted = RobotMotionController_ArmWithReason(
                controller, now_us, &reason);
        }
        if (accepted != 0U)
        {
            /*
             * Bench ARM requests the existing NC-loop relay permit only after
             * the controller accepts. PC1 is a request, never contact feedback.
             * The physical NC E-STOP remains the independent coil-power break.
             */
            {
                uint8_t relay_result = RobotRelayPermitPolicy_Apply(
                    &firmware_relay_permit_policy, ROBOT_RELAY_POLICY_ARM_ACCEPTED);
                (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
                    ROBOT_MOTION_DIAG_EVENT_RELAY_PERMIT_ACTION,
                    ROBOT_MOTION_DIAG_SOURCE_RELAY_PERMIT_POLICY, 2U, request_id,
                    ROBOT_RELAY_POLICY_ARM_ACCEPTED, relay_result, 1U, 0xFFFFFFFFUL);
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
                FirmwareDiagnostic_TraceRelayGpio(now_us, request_id);
#endif
                if (relay_result == 0U)
                {
                    RobotMotionController_Disarm(controller, now_us);
                    accepted = 0U;
                    reason = ROBOT_MOTION_ARM_REASON_INTERLOCK_OPEN;
                }
            }
        }
    }
    else if (operation == 2U) /* DISARM */
    {
        RobotMotionController_Disarm(controller, now_us);
        {
            uint8_t relay_result = RobotRelayPermitPolicy_Apply(
                &firmware_relay_permit_policy, ROBOT_RELAY_POLICY_DISARM);
            (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
                ROBOT_MOTION_DIAG_EVENT_RELAY_PERMIT_ACTION,
                ROBOT_MOTION_DIAG_SOURCE_RELAY_PERMIT_POLICY, 2U, request_id,
                ROBOT_RELAY_POLICY_DISARM, relay_result, 0U, 0xFFFFFFFFUL);
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
            FirmwareDiagnostic_TraceRelayGpio(now_us, request_id);
#endif
        }
        accepted = 1U;
    }
    else
    {
        reason = ROBOT_MOTION_ARM_REASON_NOT_INITIALIZED;
    }

    if (out_state != NULL)
        *out_state = (uint8_t)RobotMotionController_GetState(controller);
    if (out_reason != NULL)
        *out_reason = (uint8_t)reason;
    if (out_armed != NULL)
        *out_armed = controller->armed;
    if (out_fault_flags != NULL)
        *out_fault_flags = RobotMotionController_GetFaultFlags(controller);

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    (void)memset(&lcd_event, 0, sizeof(lcd_event));
    lcd_event.event_type = (accepted != 0U) ?
        LCD_DIAG_EVENT_BENCH_CONTROL_ACCEPTED :
        LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED;
    lcd_event.source = operation;
    lcd_event.argument0 = request_id;
    lcd_event.argument1 = (uint32_t)reason |
        ((uint32_t)RobotMotionController_GetState(controller) << 8) |
        ((uint32_t)(controller->armed != 0U) << 11);
    lcd_event.argument2 = RobotMotionController_GetFaultFlags(controller);
    LCD_DiagnosticPublishEvent(&lcd_event);
#endif
#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
    if (operation == 1U) host_last_arm_result_reason = (uint8_t)reason;
#endif
    if (operation == 1U)
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
            ROBOT_MOTION_DIAG_EVENT_ARM_RESULT, ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
            0U, request_id, accepted, (int32_t)reason,
            (int32_t)RobotMotionController_GetState(controller),
            RobotMotionController_GetFaultFlags(controller));
    else
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, now_us,
            ROBOT_MOTION_DIAG_EVENT_DISARM_RESULT, ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER,
            0U, request_id, accepted, (int32_t)RobotMotionController_GetState(controller),
            (uint32_t)controller->armed, RobotMotionController_GetFaultFlags(controller));
    return accepted;
}


#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
static uint8_t FirmwareBenchStartupDuty(
    void *context, uint16_t left_permille, uint16_t right_permille,
    uint32_t now_us, RobotTractionStartupDutyV1Response *out_response)
{
    RobotMotionController *controller = (RobotMotionController *)context;
    RobotMotionPlatformFeedback platform_feedback;
    RobotMotionControllerState state;
    uint32_t fault_flags = 0U;
    uint8_t reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_NONE;
    uint8_t accepted = 0U;
    (void)now_us;
    if (out_response == NULL) return 0U;
    out_response->requested_left_permille = left_permille;
    out_response->requested_right_permille = right_permille;
    out_response->controller_state = ROBOT_MOTION_CONTROLLER_FAULT;
    out_response->armed = 0U;
    out_response->fault_flags = 0x80000000UL;
    out_response->applied_left_permille = (motion_platform_adapter.initialized != 0U) ?
        motion_platform_adapter.config.startup[ROBOT_WHEEL_ENCODER_LEFT].startup_duty_permille :
        ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE;
    out_response->applied_right_permille = (motion_platform_adapter.initialized != 0U) ?
        motion_platform_adapter.config.startup[ROBOT_WHEEL_ENCODER_RIGHT].startup_duty_permille :
        ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE;
    if ((controller == NULL) || (controller->initialized == 0U))
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_INITIALIZED;
        goto finish;
    }
    state = RobotMotionController_GetState(controller);
    out_response->controller_state = (uint8_t)state;
    out_response->armed = controller->armed;
    fault_flags = RobotMotionController_GetFaultFlags(controller);
    if ((motion_control_scheduler.fault_latched != 0U) ||
        (state == ROBOT_MOTION_CONTROLLER_FAULT) || (fault_flags != 0U))
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_FAULT_LATCHED;
        goto finish;
    }
    if (controller->armed != 0U)
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_ARMED;
        goto finish;
    }
    if (state == ROBOT_MOTION_CONTROLLER_STOPPING)
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_STOP_IN_PROGRESS;
        goto finish;
    }
    if (state != ROBOT_MOTION_CONTROLLER_SAFE_STANDBY)
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_SAFE_STATE;
        goto finish;
    }
    if ((controller->stop_request_active != 0U) ||
        (motion_bench.control_dispatcher.session_change_pending != 0U) ||
        (motion_bench.control_dispatcher.stop_slot.valid != 0U) ||
        (motion_bench.control_dispatcher.set_motion_slot.valid != 0U))
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_STOP_IN_PROGRESS;
        goto finish;
    }
    if ((motion_platform_adapter.initialized == 0U) ||
        (motion_platform_adapter.drive_started == 0U) ||
        (motion_platform_adapter.output_fault != 0U) ||
        (motion_platform_adapter.traction_fault_latched != 0U) ||
        (motion_platform_adapter.drive == NULL))
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_PLATFORM_FAULT;
        goto finish;
    }
    if ((RobotStm32VacuumPlatformAdapter_ReadMotionFeedback(
             &motion_platform_adapter, &platform_feedback) != ROBOT_MOTION_PLATFORM_OK) ||
        (platform_feedback.feedback_valid == 0U) ||
        (platform_feedback.platform_ready == 0U) ||
        (platform_feedback.interlocks_ok == 0U))
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_PLATFORM_FAULT;
        goto finish;
    }
    if ((platform_feedback.stopped == 0U) ||
        (motion_platform_adapter.active_mask != 0U) ||
        (motion_platform_adapter.wheel_mode[ROBOT_WHEEL_ENCODER_LEFT] != WHEEL_CONTROL_INACTIVE) ||
        (motion_platform_adapter.wheel_mode[ROBOT_WHEEL_ENCODER_RIGHT] != WHEEL_CONTROL_INACTIVE) ||
        (motion_platform_adapter.drive->left_command_permille != 0) ||
        (motion_platform_adapter.drive->right_command_permille != 0) ||
        (motion_platform_adapter.drive->left_prepared_direction != 0) ||
        (motion_platform_adapter.drive->right_prepared_direction != 0))
    {
        reason = ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_STOPPED;
        goto finish;
    }
    if (RobotStm32VacuumPlatformAdapter_SetStartupDutyPermille(
            &motion_platform_adapter, left_permille, right_permille) == 0U)
    {
        reason = ((left_permille > 1000U) || (right_permille > 1000U)) ?
            ROBOT_TRACTION_STARTUP_DUTY_REASON_BAD_DUTY :
            ROBOT_TRACTION_STARTUP_DUTY_REASON_NOT_STOPPED;
        goto finish;
    }
    accepted = 1U;
finish:
    out_response->result = accepted ? ROBOT_TRACTION_STARTUP_DUTY_RESULT_ACCEPTED :
                                      ROBOT_TRACTION_STARTUP_DUTY_RESULT_REJECTED;
    out_response->reason = reason;
    out_response->fault_flags = fault_flags;
    if (controller != NULL && controller->initialized != 0U)
    {
        out_response->controller_state = (uint8_t)RobotMotionController_GetState(controller);
        out_response->armed = controller->armed;
        out_response->fault_flags = RobotMotionController_GetFaultFlags(controller);
    }
    out_response->applied_left_permille = (motion_platform_adapter.initialized != 0U) ?
        motion_platform_adapter.config.startup[ROBOT_WHEEL_ENCODER_LEFT].startup_duty_permille :
        ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE;
    out_response->applied_right_permille = (motion_platform_adapter.initialized != 0U) ?
        motion_platform_adapter.config.startup[ROBOT_WHEEL_ENCODER_RIGHT].startup_duty_permille :
        ROBOT_STM32_VACUUM_DEFAULT_STARTUP_DUTY_PERMILLE;
    return accepted;
}

#endif /* !ROBOT_FIRMWARE_APP_HOST_TEST */

#ifdef ROBOT_FIRMWARE_APP_HOST_TEST
uint8_t RobotFirmwareApp_HostTestInit(
    const RobotMotionPlatformOps *platform_ops, void *platform_context)
{
  RobotFirmwareApp_PreInit();
  czar_tx_length = 0U;
  czar_pending_rx_us = 0U;
  czar_tx_session_id = 0U;
  czar_tx_sequence = 0U;
  czar_tx_last_complete_us = 0U;
  czar_tx_retry_count = 0U;
  czar_tx_state = CZAR_TX_IDLE;
  (void)memset(&czar_queued_request, 0, sizeof(czar_queued_request));
  (void)memset(czar_queued_payload, 0, sizeof(czar_queued_payload));
  czar_queued_rx_us = 0U;
  czar_queued_request_valid = 0U;
  RobotServiceTimingProbe_Init(&service_timing_probe);
  RobotServiceStageTiming_Init(&service_stage_timing_probe);
  service_stage_timing_last_report_us = TIM2->CNT;
  RobotMotionBench_SetServiceTimingProbe(&motion_bench, &service_timing_probe);
  if (RobotControlScheduler_Init(&motion_control_scheduler, TIM2->CNT,
                                 MOTION_CONTROL_TICK_PERIOD_US,
                                 MOTION_CONTROL_MAX_LATENESS_US) == 0U)
    return 0U;
  motion_scheduler_fault_handled = 0U;
  motion_scheduler_fault_maintenance_next_us = 0U;
  host_relay_permit = 0U;
  host_last_arm_result_reason = 0xFFU;
  if (RobotMotionController_Init(&motion_controller,
          &motion_bench.control_dispatcher, platform_ops, platform_context,
          &motion_controller_config) == 0U)
    return 0U;
  /* Controller readiness remains revoked until explicit BENCH_CONTROL ARM. */
  RobotMotionBench_SetControlHandler(
      &motion_bench, FirmwareBenchControl, &motion_controller);
  RobotMotionController_SetDiagnosticObserver(
      &motion_controller, FirmwareMotionDiagnosticObserver, &motion_bench);
  return 1U;
}

RobotMotionControllerState RobotFirmwareApp_HostTestGetMotionState(void)
{
  return RobotMotionController_GetState(&motion_controller);
}

uint8_t RobotFirmwareApp_HostTestIsArmed(void)
{
  return motion_controller.armed;
}

uint8_t RobotFirmwareApp_HostTestGetRelayPermit(void)
{
  return host_relay_permit;
}

uint8_t RobotFirmwareApp_HostTestGetStopActive(void)
{
  return motion_controller.stop_request_active;
}

uint8_t RobotFirmwareApp_HostTestGetMotionControllerReady(void)
{
  return motion_bench.control_dispatcher.motion_controller_ready;
}

uint8_t RobotFirmwareApp_HostTestGetStopSlotValid(void)
{
  return motion_bench.control_dispatcher.stop_slot.valid;
}

uint8_t RobotFirmwareApp_HostTestGetSessionChangePending(void)
{
  return motion_bench.control_dispatcher.session_change_pending;
}
uint8_t RobotFirmwareApp_HostTestGetSchedulerFaultLatched(void)
{
  return motion_control_scheduler.fault_latched;
}
uint8_t RobotFirmwareApp_HostTestGetLastArmResultReason(void)
{
  return host_last_arm_result_reason;
}

#endif

void RobotFirmwareApp_PreInit(void)
{

  CzarParser_Init(&czar_parser);
  RobotMotionBench_Init(&motion_bench);
  
}

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
void RobotFirmwareApp_Init(void)
{

  /* Power permission relay is forced OFF before runtime services start. */
  RobotEstopRelay_Init();
#if ROBOT_UART_TRACE_ENABLE
  FirmwareUartTrace_Init();
#endif

  if (HAL_TIM_Base_Start(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  RobotServiceTimingProbe_Init(&service_timing_probe);
  RobotServiceStageTiming_Init(&service_stage_timing_probe);
  service_stage_timing_last_report_us = TIM2->CNT;
  RobotMotionBench_SetServiceTimingProbe(&motion_bench, &service_timing_probe);

  if (RobotControlScheduler_Init(&motion_control_scheduler,
                                 TIM2->CNT,
                                 MOTION_CONTROL_TICK_PERIOD_US,
                                 MOTION_CONTROL_MAX_LATENESS_US) == 0U)
  {
    Error_Handler();
  }
  motion_scheduler_fault_handled = 0U;
  motion_scheduler_fault_maintenance_next_us = 0U;

  /* TIM5 CH1/CH2 are single-channel wheel pulse inputs; direction is inferred. */
  if (RobotWheelEncoder_Init(&wheel_encoder, &htim5) == 0U)
  {
    Error_Handler();
  }

  /*
   * Bind the live TIM5 capture owner to the production adapter and L298N.
   * StartZero starts both PWM carriers with compare=0; it does not command
   * wheel torque. Physical movement still requires an accepted motion target.
   */
  if (RobotStm32VacuumPlatformAdapter_Init(
          &motion_platform_adapter, &wheel_encoder, &traction_config) == 0U)
  {
    Error_Handler();
  }
  motion_diag_previous_output_fault = motion_platform_adapter.output_fault;
  motion_diag_previous_output_fault_valid = 1U;
  if (RobotL298nDrive_Init(
          &traction_drive,
          &htim1, TIM_CHANNEL_1,
          &htim3, TIM_CHANNEL_2,
          0U, 0U) != ROBOT_L298N_OK)
  {
    Error_Handler();
  }
  if ((RobotStm32VacuumPlatformAdapter_AttachDrive(
           &motion_platform_adapter, &traction_drive, 50000U) == 0U) ||
      (RobotStm32VacuumPlatformAdapter_StartDrive(
           &motion_platform_adapter) == 0U))
  {
    Error_Handler();
  }

  /*
   * Supervised first-motion bench profile. The initial ARM exception is
   * limited to the known zero-output boot state; after a wheel has been
   * driven, STOP completion requires the adapter's encoder-derived quiet
   * qualifier. Speed and lease limits are deliberately conservative.
   */
  if (RobotMotionController_Init(
          &motion_controller,
          &motion_bench.control_dispatcher,
          RobotStm32VacuumPlatformAdapter_GetMotionPlatformOps(),
          &motion_platform_adapter,
          &motion_controller_config) == 0U)
  {
    Error_Handler();
  }
  RobotControlDispatcher_SetMotionControllerReady(
      &motion_bench.control_dispatcher, 0U);
  RobotMotionBench_SetControlHandler(
      &motion_bench, FirmwareBenchControl, &motion_controller);
  RobotMotionBench_SetStartupDutyHandler(
      &motion_bench, FirmwareBenchStartupDuty, &motion_controller);
  RobotMotionController_SetDiagnosticObserver(
      &motion_controller, FirmwareMotionDiagnosticObserver, &motion_bench);
  RobotStm32VacuumPlatformAdapter_SetDiagnosticObserver(
      &motion_platform_adapter, FirmwareMotionDiagnosticObserver, &motion_bench);

  RobotMotionLed_Init();

  /* LCD is an observer only; the validated HM-style PCF8574 profile is enabled. */
  LCD_DiagnosticInit();
  LCDRenderer_Init();
  I2CAsyncTransport_Init(&hi2c2);
  (void)LCD2004_BoardInit();
  
}

#else
void RobotFirmwareApp_Init(void)
{
  RobotFirmwareApp_PreInit();
}
#endif /* ROBOT_FIRMWARE_APP_HOST_TEST */

void RobotFirmwareApp_Service(void)
{
    /* Apply an explicit timing reset only after the previous call ended. */
    (void)RobotMotionBench_ApplyPendingServiceTimingReset(&motion_bench);
    (void)RobotServiceTimingProbe_Begin(&service_timing_probe, TIM2->CNT);

    /*
     * Fixed-phase motion tick. The main loop continues servicing USB/IMU/LCD
     * between ticks; only the motion state machine and traction cycle are paced.
     * A scheduler overrun is fail-closed: disarm and execute the local stop path
     * immediately, then keep the scheduler fault latched (no catch-up bursts).
     */
    {
      uint32_t scheduler_block_start_us = TIM2->CNT;
      uint32_t control_now_us = TIM2->CNT;
      RobotControlSchedulerResult tick =
          RobotControlScheduler_Poll(&motion_control_scheduler,
                                     control_now_us);
      uint8_t scheduler_overrun_stage =
          (tick == ROBOT_CONTROL_SCHEDULER_OVERRUN) ? 1U : 0U;
      uint32_t scheduler_overrun_measurement_us =
          (scheduler_overrun_stage != 0U) ?
              (uint32_t)(control_now_us -
                         motion_control_scheduler.next_deadline_us) : 0U;

      if (tick == ROBOT_CONTROL_SCHEDULER_DUE)
      {
        /*
         * Refresh the atomic encoder pair and both speed estimates on every
         * motion tick, including standby. The traction service then consumes
         * the same live capture owner whenever a valid target is active.
         */
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
        {
          uint32_t stage_started_us = TIM2->CNT;
          (void)RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback(
              &motion_platform_adapter);
          FirmwareServiceStageTiming_Record(
              ROBOT_SERVICE_STAGE_ENCODER_FEEDBACK_UPDATE, stage_started_us);
        }
#endif
        if (RobotControlDispatcher_TakeSessionChange(
                &motion_bench.control_dispatcher) != 0U)
        {
          RobotMotionController_StopForSessionChange(
              &motion_controller, control_now_us);
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
          (void)RobotStm32VacuumPlatformAdapter_ResetStartupDutyPermille(&motion_platform_adapter);
#endif
        }
        {
          uint8_t stop_pending =
              motion_bench.control_dispatcher.stop_slot.valid;
          uint8_t motion_pending =
              motion_bench.control_dispatcher.set_motion_slot.valid;
          uint8_t command_pending =
              (stop_pending != 0U) || (motion_pending != 0U);
          uint32_t pending_command_id = (stop_pending != 0U) ?
              motion_bench.control_dispatcher.stop_slot.command.command_id :
              ((motion_pending != 0U) ?
               motion_bench.control_dispatcher.set_motion_slot.command.command_id :
               0xFFFFFFFFUL);
          uint8_t state_before =
              (uint8_t)RobotMotionController_GetState(&motion_controller);

          if (command_pending != 0U)
          {
            uint32_t slot_flags = (uint32_t)stop_pending |
                ((uint32_t)motion_pending << 8) |
                ((uint32_t)motion_bench.control_dispatcher.motion_controller_ready << 16);
            (void)RobotMotionBench_DiagnosticPush(&motion_bench,
                control_now_us, ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STEP_ENTER,
                ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER, 0U,
                pending_command_id, state_before, motion_controller.armed,
                slot_flags, motion_control_scheduler.fault_latched);
          }

          {
            uint32_t stage_started_us = TIM2->CNT;
            RobotMotionController_Step(&motion_controller, stage_started_us);
            FirmwareServiceStageTiming_Record(
                ROBOT_SERVICE_STAGE_MOTION_CONTROLLER_STEP, stage_started_us);
          }
          if (command_pending != 0U)
          {
            uint32_t slot_flags_after =
                (uint32_t)motion_bench.control_dispatcher.stop_slot.valid |
                ((uint32_t)motion_bench.control_dispatcher.set_motion_slot.valid << 8) |
                ((uint32_t)motion_bench.control_dispatcher.motion_controller_ready << 16);
            (void)RobotMotionBench_DiagnosticPush(&motion_bench,
                TIM2->CNT, ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STEP_EXIT,
                ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER, 0U,
                pending_command_id,
                (int32_t)RobotMotionController_GetState(&motion_controller),
                motion_controller.armed, slot_flags_after,
                RobotMotionController_GetFaultFlags(&motion_controller));
          }
        }
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
        {
          uint8_t expired = RobotControlDispatcher_IsLinkWatchdogExpired(
              &motion_bench.control_dispatcher, control_now_us,
              ROBOT_MOTION_BENCH_LINK_WATCHDOG_TIMEOUT_US);
          if ((expired != 0U) && (motion_controller.armed != 0U) &&
              (motion_diag_watchdog_logged == 0U))
          {
            uint8_t unavailable = (motion_bench.control_dispatcher.heartbeat_seen == 0U);
            uint32_t age_us = unavailable ? 0xFFFFFFFFUL :
                (uint32_t)(control_now_us - motion_bench.control_dispatcher.last_heartbeat_us);
            (void)RobotMotionBench_DiagnosticPush(&motion_bench, control_now_us,
                ROBOT_MOTION_DIAG_EVENT_WATCHDOG_EXPIRED,
                ROBOT_MOTION_DIAG_SOURCE_CONTROL_DISPATCHER, unavailable ? 2U : 0U,
                motion_bench.control_dispatcher.active_command_id, 1, (int32_t)age_us,
                RobotMotionController_GetState(&motion_controller),
                RobotMotionController_GetFaultFlags(&motion_controller));
            motion_diag_watchdog_logged = 1U;
          }
          else if ((expired == 0U) || (motion_controller.armed == 0U))
            motion_diag_watchdog_logged = 0U;

          expired = RobotControlDispatcher_IsCommandLeaseExpired(
              &motion_bench.control_dispatcher, control_now_us);
          if ((expired != 0U) && (motion_diag_lease_logged == 0U))
          {
            uint32_t age_us = (uint32_t)(control_now_us -
                motion_bench.control_dispatcher.command_lease_start_us);
            (void)RobotMotionBench_DiagnosticPush(&motion_bench, control_now_us,
                ROBOT_MOTION_DIAG_EVENT_COMMAND_LEASE_EXPIRED,
                ROBOT_MOTION_DIAG_SOURCE_CONTROL_DISPATCHER, 0U,
                motion_bench.control_dispatcher.active_command_id,
                (int32_t)motion_bench.control_dispatcher.active_command_id,
                (int32_t)age_us, RobotMotionController_GetState(&motion_controller),
                RobotMotionController_GetFaultFlags(&motion_controller));
            motion_diag_lease_logged = 1U;
          }
          else if (expired == 0U) motion_diag_lease_logged = 0U;
        }
        {

          uint8_t state = (uint8_t)RobotMotionController_GetState(&motion_controller);
          if (motion_diag_previous_controller_state != state)
          {
            (void)RobotMotionBench_DiagnosticPush(&motion_bench, control_now_us,
                ROBOT_MOTION_DIAG_EVENT_CONTROLLER_STATE,
                ROBOT_MOTION_DIAG_SOURCE_MOTION_CONTROLLER, 2U,
                motion_bench.control_dispatcher.active_command_id,
                motion_diag_previous_controller_state, state, 0xFFFFFFFFUL,
                RobotMotionController_GetFaultFlags(&motion_controller));
            motion_diag_previous_controller_state = state;
          }
        }
#endif

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
        if ((motion_platform_adapter.initialized != 0U) &&
            (motion_platform_adapter.drive_started != 0U) &&
            (motion_platform_adapter.control.target_valid != 0U))
        {
          uint32_t stage_started_us = TIM2->CNT;
          (void)RobotStm32VacuumPlatformAdapter_Service(
              &motion_platform_adapter);
          FirmwareServiceStageTiming_Record(
              ROBOT_SERVICE_STAGE_TRACTION_ADAPTER_SERVICE, stage_started_us);
        }
        MotionDiagnostic_TraceTraction(TIM2->CNT);
#endif

        tick = RobotControlScheduler_Complete(
            &motion_control_scheduler, TIM2->CNT);
        if (tick == ROBOT_CONTROL_SCHEDULER_OVERRUN)
        {
          scheduler_overrun_stage = 2U;
          scheduler_overrun_measurement_us =
              (uint32_t)(TIM2->CNT - motion_control_scheduler.cycle_started_us);
        }
      }

      if ((tick == ROBOT_CONTROL_SCHEDULER_OVERRUN) &&
          (motion_scheduler_fault_handled == 0U))
      {
        motion_scheduler_fault_handled = 1U;
        /*
         * One event per latched scheduler fault. Stage 1 is late Poll/start;
         * stage 2 is execution time exceeding the configured control period.
         */
        uint32_t fault_stop_started_us = TIM2->CNT;
        uint32_t stage_started_us;
        (void)RobotMotionBench_DiagnosticPush(&motion_bench, TIM2->CNT,
            ROBOT_MOTION_DIAG_EVENT_SCHEDULER_OVERRUN,
            ROBOT_MOTION_DIAG_SOURCE_FIRMWARE_APP, 0U,
            motion_bench.control_dispatcher.active_command_id,
            scheduler_overrun_stage,
            (int32_t)scheduler_overrun_measurement_us,
            motion_control_scheduler.missed_deadline_count,
            motion_control_scheduler.execution_overrun_count);
        RobotMotionController_Disarm(&motion_controller, TIM2->CNT);
        stage_started_us = TIM2->CNT;
        RobotMotionController_Step(&motion_controller, stage_started_us);
        FirmwareServiceStageTiming_Record(
            ROBOT_SERVICE_STAGE_MOTION_CONTROLLER_STEP, stage_started_us);

#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
        if ((motion_platform_adapter.initialized != 0U) &&
            (motion_platform_adapter.drive_started != 0U) &&
            (motion_platform_adapter.control.target_valid != 0U))
        {
          stage_started_us = TIM2->CNT;
          (void)RobotStm32VacuumPlatformAdapter_Service(
              &motion_platform_adapter);
          FirmwareServiceStageTiming_Record(
              ROBOT_SERVICE_STAGE_TRACTION_ADAPTER_SERVICE, stage_started_us);
        }
#endif
        motion_scheduler_fault_maintenance_next_us =
            TIM2->CNT + MOTION_CONTROL_TICK_PERIOD_US;
        FirmwareServiceStageTiming_Record(
            ROBOT_SERVICE_STAGE_SCHEDULER_FAULT_STOP_SERVICE,
            fault_stop_started_us);
      }

      /* A latched controller/scheduler fault revokes the relay permit. */
      if (RobotMotionController_GetState(&motion_controller) ==
          ROBOT_MOTION_CONTROLLER_FAULT)
      {
        (void)RobotRelayPermitPolicy_Apply(
            &firmware_relay_permit_policy, ROBOT_RELAY_POLICY_FAULT);
      }
      FirmwareServiceStageTiming_Record(
          ROBOT_SERVICE_STAGE_CONTROL_SCHEDULER_BLOCK,
          scheduler_block_start_us);
    }

    /* Scheduler remains latched; only local stop progression is serviced. */
    FirmwareMotionSchedulerFaultStopMaintenance();

    /* Advance local brush/vacuum leases and force outputs OFF on link loss. */
    {
      uint32_t stage_started_us = TIM2->CNT;
      RobotMotionBench_ServicePeripherals(&motion_bench, TIM2->CNT);
      FirmwareServiceStageTiming_Record(
          ROBOT_SERVICE_STAGE_PERIPHERAL_SERVICE, stage_started_us);
    }

    /* Advance LED pulse timing without blocking the USB service loop. */
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    {
      uint32_t stage_started_us = TIM2->CNT;
      RobotMotionLed_Service(TIM2->CNT);
      FirmwareServiceStageTiming_Record(ROBOT_SERVICE_STAGE_LED_SERVICE, stage_started_us);
    }
#endif
    /* Retire a completed IN transfer and service any pending application response. */
    {
      uint32_t stage_started_us = TIM2->CNT;
      CZAR_TxPump();
      FirmwareServiceStageTiming_Record(ROBOT_SERVICE_STAGE_CZAR_TX_PUMP, stage_started_us);
    }

    /*
     * Overflow means stream discontinuity: flush ambiguous bytes and discard
     * the parser's partial candidate before feeding post-overflow data.
     */
    {
      uint32_t stage_started_us = TIM2->CNT;
      if (CDC_TakeRxOverflow() != 0U)
        CzarParser_NotifyDiscontinuity(&czar_parser);
      {
        uint16_t rx_length = CDC_Read(czar_rx_chunk, sizeof(czar_rx_chunk));
        if (rx_length > 0U)
          CzarParser_Feed(&czar_parser, czar_rx_chunk, rx_length, CZAR_OnFrame, NULL);
      }
      FirmwareServiceStageTiming_Record(ROBOT_SERVICE_STAGE_CZAR_RX_PARSE, stage_started_us);
    }
    {
      uint32_t stage_started_us = TIM2->CNT;
      CZAR_TxPump();
      FirmwareServiceStageTiming_Record(ROBOT_SERVICE_STAGE_CZAR_TX_PUMP, stage_started_us);
    }
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    {
      uint32_t stage_started_us = TIM2->CNT;
      RobotMotionLed_Service(TIM2->CNT);
      FirmwareServiceStageTiming_Record(ROBOT_SERVICE_STAGE_LED_SERVICE, stage_started_us);
    }
#endif

    /*
     * Admit each low-priority stage separately. A preceding service may use
     * the remaining slack, so later LCD/I2C work must re-check the deadline.
     * Each operation remains non-waiting; no stage is allowed to borrow the
     * next motion tick's reserved background guard.
     */
#ifndef ROBOT_FIRMWARE_APP_HOST_TEST
    if (RobotControlScheduler_HasBackgroundBudget(
            &motion_control_scheduler, TIM2->CNT,
            MOTION_CONTROL_BACKGROUND_GUARD_US) != 0U)
    {
      uint32_t stage_started_us = TIM2->CNT;
      I2CAsyncTransport_Service();
      FirmwareServiceStageTiming_Record(
          ROBOT_SERVICE_STAGE_I2C_TRANSPORT_SERVICE, stage_started_us);
    }
    if (RobotControlScheduler_HasBackgroundBudget(
            &motion_control_scheduler, TIM2->CNT,
            MOTION_CONTROL_BACKGROUND_GUARD_US) != 0U)
    {
      uint32_t stage_started_us = TIM2->CNT;
      LCD_ObserveSources();
      FirmwareServiceStageTiming_Record(
          ROBOT_SERVICE_STAGE_LCD_OBSERVE_SOURCES, stage_started_us);
    }
    if (RobotControlScheduler_HasBackgroundBudget(
            &motion_control_scheduler, TIM2->CNT,
            MOTION_CONTROL_BACKGROUND_GUARD_US) != 0U)
    {
      uint32_t stage_started_us = TIM2->CNT;
      LCDRenderer_Service(HAL_GetTick());
      FirmwareServiceStageTiming_Record(
          ROBOT_SERVICE_STAGE_LCD_RENDERER_SERVICE, stage_started_us);
    }
    if (RobotControlScheduler_HasBackgroundBudget(
            &motion_control_scheduler, TIM2->CNT,
            MOTION_CONTROL_BACKGROUND_GUARD_US) != 0U)
    {
      uint32_t stage_started_us = TIM2->CNT;
      LCD2004_Service();
      FirmwareServiceStageTiming_Record(
          ROBOT_SERVICE_STAGE_LCD2004_SERVICE, stage_started_us);
    }
#endif
#if ROBOT_UART_TRACE_ENABLE && !defined(ROBOT_FIRMWARE_APP_HOST_TEST)
    /* Also drain after a latched scheduler fault, but preserve stop-maintenance slack. */
    if ((RobotControlScheduler_HasBackgroundBudget(
             &motion_control_scheduler, TIM2->CNT,
             MOTION_CONTROL_BACKGROUND_GUARD_US) != 0U) ||
        ((motion_control_scheduler.fault_latched != 0U) &&
         ((int32_t)(motion_scheduler_fault_maintenance_next_us - TIM2->CNT) >
          (int32_t)MOTION_CONTROL_BACKGROUND_GUARD_US)))
    {
      FirmwareUartTrace_Service();
    }
#endif
    FirmwareServiceStageTiming_Report(TIM2->CNT);
    (void)RobotServiceTimingProbe_End(&service_timing_probe, TIM2->CNT);
}
