#include "robot_wheel_encoder.h"
#include "tim.h"
#include <stdint.h>
#include <stddef.h>

#define MAILBOX_RESULT  (*(volatile uint32_t *)0x20000004U)
#define MAILBOX_DETAIL0 (*(volatile uint32_t *)0x20000008U)
#define MAILBOX_DETAIL1 (*(volatile uint32_t *)0x2000000CU)
#define MAILBOX_DETAIL2 (*(volatile uint32_t *)0x20000010U)
#define MAILBOX_DETAIL3 (*(volatile uint32_t *)0x20000014U)

TIM_HandleTypeDef htim2;
static TIM_HandleTypeDef htim5;
static RobotWheelEncoder encoder;
static uint32_t start_calls;
static uint32_t stop_calls;
static uint32_t fail_start_channel = UINT32_MAX;
static uint32_t inject_capture_on_start;
static uint32_t inject_capture_on_stop;
static uint32_t primask;
static uint32_t disable_count;
static uint32_t enable_count;

void *memset(void *dst, int value, size_t count)
{
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0U; i < count; ++i) p[i] = (uint8_t)value;
    return dst;
}
uint32_t __get_PRIMASK(void) { return primask; }
void __disable_irq(void) { primask = 1U; disable_count++; }
void __enable_irq(void) { primask = 0U; enable_count++; }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch)
{
    (void)h;
    start_calls++;
    if ((inject_capture_on_start != 0U) && (ch == TIM_CHANNEL_1))
    {
        inject_capture_on_start = 0U;
        h->Channel = HAL_TIM_ACTIVE_CHANNEL_1;
        h->Instance->CCR1 = 0x1234U;
        HAL_TIM_IC_CaptureCallback(h);
    }
    return (ch == fail_start_channel) ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch)
{
    stop_calls++;
    if ((inject_capture_on_stop != 0U) && (ch == TIM_CHANNEL_1))
    {
        inject_capture_on_stop = 0U;
        h->Channel = HAL_TIM_ACTIVE_CHANNEL_1;
        h->Instance->CCR1 = 0x5678U;
        HAL_TIM_IC_CaptureCallback(h);
    }
    return HAL_OK;
}
uint32_t HAL_TIM_GetActiveChannel(TIM_HandleTypeDef *h) { return (uint32_t)h->Channel; }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch)
{
    return (ch == TIM_CHANNEL_1) ? h->Instance->CCR1 : h->Instance->CCR2;
}

static uint32_t failures;
#define CHECK(x) do { if (!(x)) failures++; } while (0)

static void inject_capture(uint32_t channel, uint32_t ticks, uint32_t now_us)
{
    htim5.Channel = (channel == TIM_CHANNEL_1) ?
        HAL_TIM_ACTIVE_CHANNEL_1 : HAL_TIM_ACTIVE_CHANNEL_2;
    if (channel == TIM_CHANNEL_1) htim5.Instance->CCR1 = ticks;
    else htim5.Instance->CCR2 = ticks;
    htim2.Instance->CNT = now_us;
    HAL_TIM_IC_CaptureCallback(&htim5);
}

static void test_init_and_atomic_snapshot(void)
{
    RobotWheelEncoderSnapshot s;
    inject_capture_on_start = 1U;
    CHECK(RobotWheelEncoder_Init(&encoder, &htim5) == 1U);
    CHECK(encoder.capture_active == 1U);
    CHECK(start_calls == 2U);
    CHECK(encoder.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] == 0U);
    CHECK(RobotWheelEncoder_Init(&encoder, &htim5) == 0U);

    inject_capture(TIM_CHANNEL_1, 1000U, 1100U);
    inject_capture(TIM_CHANNEL_2, 2000U, 1200U);
    inject_capture(TIM_CHANNEL_1, 1500U, 1600U);
    inject_capture(TIM_CHANNEL_2, 2600U, 1700U);

    CHECK(RobotWheelEncoder_GetSnapshot(&encoder, &s) == 1U);
    CHECK(s.pulse_count[0] == 2U && s.pulse_count[1] == 2U);
    CHECK(s.pulse_period_us[0] == 500U);
    CHECK(s.pulse_period_us[1] == 600U);
    CHECK(s.last_edge_timestamp_us[0] == 1600U);
    CHECK(s.last_edge_timestamp_us[1] == 1700U);
    CHECK(s.edge_seen[0] == 1U && s.edge_seen[1] == 1U);
    CHECK(s.snapshot_timestamp_us == 1700U);
    CHECK(s.capture_active == 1U);
    CHECK(disable_count == 1U && enable_count == 1U && primask == 0U);

    /* A caller that entered with IRQs masked must leave them masked. */
    primask = 1U;
    CHECK(RobotWheelEncoder_GetSnapshot(&encoder, &s) == 1U);
    CHECK(primask == 1U);
    CHECK(disable_count == 2U && enable_count == 1U);
    primask = 0U;

    inject_capture_on_stop = 1U;
    RobotWheelEncoder_DeInit(&encoder);
    CHECK(stop_calls == 2U);
    CHECK(encoder.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] == 2U);
}

static void test_capture_wrap_and_channel_isolation(void)
{
    RobotWheelEncoderSnapshot s;
    uint32_t stops_before_deinit;
    memset(&encoder, 0, sizeof(encoder));
    CHECK(RobotWheelEncoder_Init(&encoder, &htim5) == 1U);
    inject_capture(TIM_CHANNEL_1, 0xFFFFFF00U, 2000U);
    inject_capture(TIM_CHANNEL_1, 0x00000100U, 2300U);
    inject_capture(TIM_CHANNEL_2, 77U, 2400U);
    CHECK(RobotWheelEncoder_GetSnapshot(&encoder, &s) == 1U);
    CHECK(s.pulse_count[0] == 2U && s.pulse_count[1] == 1U);
    CHECK(s.pulse_period_us[0] == 512U);
    CHECK(s.pulse_period_us[1] == 0U);
    stops_before_deinit = stop_calls;
    RobotWheelEncoder_DeInit(&encoder);
    CHECK(encoder.capture_active == 0U);
    CHECK(encoder.initialized == 0U);
    CHECK((stop_calls - stops_before_deinit) == 2U);
}

static void test_wrong_timer_and_start_failures(void)
{
    RobotWheelEncoder local;
    TIM_HandleTypeDef wrong = {0};

    memset(&local, 0, sizeof(local));
    wrong.Instance = TIM2;
    CHECK(RobotWheelEncoder_Init(&local, &wrong) == 0U);

    /* CH1 failure: CH2 must never be attempted and no rollback stop is needed. */
    fail_start_channel = TIM_CHANNEL_1;
    start_calls = 0U;
    stop_calls = 0U;
    CHECK(RobotWheelEncoder_Init(&local, &htim5) == 0U);
    CHECK(start_calls == 1U);
    CHECK(stop_calls == 0U);
    CHECK(local.initialized == 0U);
    CHECK(local.capture_active == 0U);

    /* CH2 failure after CH1 success must roll CH1 back. */
    memset(&local, 0, sizeof(local));
    fail_start_channel = TIM_CHANNEL_2;
    start_calls = 0U;
    stop_calls = 0U;
    inject_capture_on_stop = 1U;
    CHECK(RobotWheelEncoder_Init(&local, &htim5) == 0U);
    CHECK(start_calls == 2U);
    CHECK(stop_calls == 1U);
    CHECK(local.initialized == 0U);
    CHECK(local.capture_active == 0U);
    CHECK(local.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] == 0U);
    fail_start_channel = UINT32_MAX;
}

int main(void)
{
    htim2.Instance = TIM2;
    htim5.Instance = TIM5;
    MAILBOX_RESULT = 0U;
    MAILBOX_DETAIL0 = MAILBOX_DETAIL1 = MAILBOX_DETAIL2 = MAILBOX_DETAIL3 = 0U;
    test_init_and_atomic_snapshot();
    test_capture_wrap_and_channel_isolation();
    test_wrong_timer_and_start_failures();
    MAILBOX_DETAIL0 = failures;
    MAILBOX_DETAIL1 = start_calls;
    MAILBOX_DETAIL2 = stop_calls;
    MAILBOX_DETAIL3 = disable_count + enable_count;
    MAILBOX_RESULT = (failures == 0U) ? 0xE0010000U : 0xE001FFFFU;
    for (;;) __asm volatile("wfi");
}
