/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "i2c.h"
#include "tim.h"
#include "usb_device.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "usbd_cdc_if.h"
#include "czar_protocol.h"
#include "robot_motion_bench.h"
#include "robot_motion_led.h"
#include "lcd2004_board_config.h"
#include "lcd2004_driver.h"
#include "lcd_diagnostic.h"
#include "lcd_renderer.h"
#include "i2c_async_transport.h"
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
#define CZAR_RX_CHUNK_SIZE 256U

#define CZAR_ACK_TIMEOUT_US       100000UL
#define CZAR_RESPONSE_MAX_RETRIES  3U
#define CZAR_TRACE_CAPACITY        128U
#define MOTION_TRACE_CAPACITY      512U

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
volatile CzarTraceRecord czar_trace_log[CZAR_TRACE_CAPACITY];
volatile uint32_t czar_trace_write_index;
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
volatile MotionTraceRecord motion_trace_log[MOTION_TRACE_CAPACITY];
volatile uint32_t motion_trace_write_index;

static CzarParser czar_parser;
static uint8_t czar_rx_chunk[CZAR_RX_CHUNK_SIZE];

static RobotMotionBench motion_bench;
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

#define LCD_SNAPSHOT_PERIOD_MS 100U
static uint32_t lcd_last_snapshot_ms;
static uint32_t lcd_local_event_id;
static uint8_t lcd_previous_link_state = 0xFFU;
static uint32_t lcd_observed_command_session;
static uint32_t lcd_observed_command_id;
static uint8_t lcd_observed_command_valid;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void CZAR_OnFrame(void *context, const CzarRequest *request);
static void CZAR_TxPump(void);
static uint32_t MotionBench_NowUs(void *context);
static uint8_t MotionBench_ScheduleLed(void *context, uint8_t action);
static void LCD_PublishEvent(uint16_t event_type,
                             uint32_t event_id,
                             uint16_t source,
                             uint32_t argument0,
                             uint32_t argument1);
static void LCD_ObserveSources(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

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

static uint32_t MotionBench_NowUs(void *context)
{
  (void)context;
  return TIM2->CNT;
}

static uint8_t MotionBench_ScheduleLed(void *context, uint8_t action)
{
  (void)context;
  return RobotMotionLed_Schedule(action, TIM2->CNT);
}

static void MotionBench_TraceDetector(void *context,
                                      uint16_t event_code,
                                      uint32_t message_id,
                                      uint32_t sample_sequence,
                                      uint16_t sensor_id)
{
  uint32_t slot = motion_trace_write_index % MOTION_TRACE_CAPACITY;
  (void)context;
  motion_trace_write_index++;
  motion_trace_log[slot].timestamp_us = TIM2->CNT;
  motion_trace_log[slot].batch_message_id = message_id;
  motion_trace_log[slot].sample_sequence = sample_sequence;
  motion_trace_log[slot].event_code = event_code;
  motion_trace_log[slot].sensor_id = sensor_id;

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
  uint32_t slot;
  if (motion_bench.last_detector_batch_message_id == 0U)
    return;
  slot = motion_trace_write_index % MOTION_TRACE_CAPACITY;
  motion_trace_write_index++;
  motion_trace_log[slot].timestamp_us = TIM2->CNT;
  motion_trace_log[slot].batch_message_id =
      motion_bench.last_detector_batch_message_id;
  motion_trace_log[slot].sample_sequence =
      motion_bench.last_detector_trigger_sample_sequence;
  motion_trace_log[slot].event_code = event_code;
  motion_trace_log[slot].sensor_id = motion_bench.last_detector_trigger_sensor_id;
}

static void CZAR_Trace(uint16_t event_code,
                         uint32_t session_id,
                         uint32_t sequence,
                         uint8_t attempt)
{
  uint32_t slot = czar_trace_write_index % CZAR_TRACE_CAPACITY;
  czar_trace_write_index++;
  czar_trace_log[slot].timestamp_us = TIM2->CNT;
  czar_trace_log[slot].session_id = session_id;
  czar_trace_log[slot].sequence = sequence;
  czar_trace_log[slot].event_code = event_code;
  czar_trace_log[slot].attempt = attempt;
  czar_trace_log[slot].reserved = 0U;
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
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
  CzarParser_Init(&czar_parser);
  RobotMotionBench_Init(&motion_bench);
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USB_DEVICE_Init();
  MX_I2C2_Init();
  MX_TIM2_Init();
  MX_TIM1_Init();
  MX_TIM3_Init();
  MX_TIM5_Init();
  MX_TIM8_Init();
  /* USER CODE BEGIN 2 */
  if (HAL_TIM_Base_Start(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  RobotMotionLed_Init();

  /* LCD is an observer only. An unverified PCF8574 mapping keeps it disabled. */
  LCD_DiagnosticInit();
  LCDRenderer_Init();
  I2CAsyncTransport_Init(&hi2c2);
  (void)LCD2004_BoardInit();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* Advance LED pulse timing without blocking the USB service loop. */
    RobotMotionLed_Service(TIM2->CNT);

    /* Retire a completed IN transfer and service any pending application response. */
    CZAR_TxPump();

    /*
     * Overflow means stream discontinuity: flush ambiguous bytes and discard
     * the parser's partial candidate before feeding post-overflow data.
     */
    if (CDC_TakeRxOverflow() != 0U)
    {
      CzarParser_NotifyDiscontinuity(&czar_parser);
    }

    /* RX parsing continues independently of the asynchronous IN transfer. */
    {
      uint16_t rx_length = CDC_Read(czar_rx_chunk, sizeof(czar_rx_chunk));
      if (rx_length > 0U)
      {
        CzarParser_Feed(&czar_parser,
                        czar_rx_chunk,
                        rx_length,
                        CZAR_OnFrame,
                        NULL);
      }
    }

    /* Submit or retry a pending response without blocking RX. */
    CZAR_TxPump();
    RobotMotionLed_Service(TIM2->CNT);

    /* Independent, non-blocking diagnostic observer service. */
    LCD_ObserveSources();
    LCDRenderer_Service(HAL_GetTick());
    LCD2004_Service();
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
