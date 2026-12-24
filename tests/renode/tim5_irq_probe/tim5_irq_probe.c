#include "robot_wheel_encoder.h"
#include "tim.h"
#include <stdint.h>
#include <stddef.h>

#define MB32(offset) (*(volatile uint32_t *)(0x20000000U + (offset)))
#define RCC_AHB1ENR (*(volatile uint32_t *)0x40023830U)
#define RCC_APB1ENR (*(volatile uint32_t *)0x40023840U)
#define GPIOA_MODER (*(volatile uint32_t *)0x40020000U)
#define GPIOA_AFRL (*(volatile uint32_t *)0x40020020U)
#define NVIC_ISER1 (*(volatile uint32_t *)0xE000E104U)

I2C_HandleTypeDef hi2c2;
PCD_HandleTypeDef hpcd_USB_OTG_FS;
TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim5;
static RobotWheelEncoder encoder;
static volatile uint32_t init_status;
static volatile uint32_t probe_faults;

void *memset(void *dst, int value, size_t count)
{
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0U; i < count; ++i) p[i] = (uint8_t)value;
    return dst;
}

/*
 * This target starts after the register-level peripheral fixture is prepared.
 * Seed the real Cube HAL handle state exactly as a successful HAL TIM init
 * leaves it, then use the vendor HAL start/IRQ/stop implementation.
 */
static void prepare_tim5_hal_handle(void)
{
    uint32_t channel;
    htim5.State = HAL_TIM_STATE_READY;
    htim5.Lock = HAL_UNLOCKED;
    for (channel = 0U; channel < 4U; ++channel) {
        htim5.ChannelState[channel] = HAL_TIM_CHANNEL_STATE_READY;
        htim5.ChannelNState[channel] = HAL_TIM_CHANNEL_STATE_READY;
    }
}

static void configure_tim5_and_tim2(void)
{
    RCC_AHB1ENR |= (1U << 0);
    RCC_APB1ENR |= (1U << 0) | (1U << 3);
    /* TIM5 is external IRQ 50: ISER1 bit 18 enables the NVIC line. */
    NVIC_ISER1 = (1U << 18);

    /* PA0 and PA1 -> AF2 (TIM5_CH1 / TIM5_CH2). */
    GPIOA_MODER = (GPIOA_MODER & ~0xFU) | 0xAU;
    GPIOA_AFRL = (GPIOA_AFRL & ~0xFFU) | 0x22U;

    htim2.Instance = TIM2;
    TIM2->CR1 = 0U;
    TIM2->PSC = 83U;
    TIM2->ARR = 0xFFFFFFFFU;
    TIM2->EGR = 1U;
    TIM2->SR = 0U;
    TIM2->CNT = 0U;
    TIM2->CR1 = 1U;

    htim5.Instance = TIM5;
    TIM5->CR1 = 0U;
    TIM5->PSC = 83U;
    TIM5->ARR = 0xFFFFFFFFU;
    /* CC1S=01 and CC2S=01: direct TI1/TI2 input capture, no filter. */
    TIM5->CCMR1 = 0x0101U;
    /* Falling edge on both channels; vendor HAL enables CC1E/CC2E. */
    TIM5->CCER = (1U << 1) | (1U << 5);
    TIM5->DIER = 0U;
    TIM5->EGR = 1U;
    TIM5->SR = 0U;
    TIM5->CNT = 0U;
    /* CEN remains clear. HAL_TIM_IC_Start_IT must start the timer. */
}

static void publish_state(void)
{
    RobotWheelEncoderSnapshot s;
    if (RobotWheelEncoder_GetSnapshot(&encoder, &s) == 0U) {
        probe_faults++;
        return;
    }
    MB32(0x20) = s.pulse_count[ROBOT_WHEEL_ENCODER_LEFT];
    MB32(0x24) = s.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT];
    MB32(0x28) = s.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT];
    MB32(0x2C) = s.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT];
    MB32(0x30) = s.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT];
    MB32(0x34) = s.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT];
    MB32(0x38) = (uint32_t)htim5.ChannelState[0];
    MB32(0x3C) = TIM5->SR;
    MB32(0x40) = probe_faults;
    MB32(0x44) = TIM5->DIER;
    MB32(0x48) = TIM5->CCER;
    MB32(0x4C) = TIM5->CR1;
    MB32(0x50) = NVIC_ISER1;
    MB32(0x54) = (uint32_t)htim5.ChannelState[1];
    MB32(0x58) = (uint32_t)htim5.Channel;
    MB32(0x5C) = (uint32_t)htim5.State;
    MB32(0x60) = s.capture_active;
    MB32(0x64) = encoder.initialized;
}

static void publish_after_deinit(void)
{
    /* GetSnapshot intentionally rejects an uninitialized encoder. */
    MB32(0x20) = encoder.pulse_count[ROBOT_WHEEL_ENCODER_LEFT];
    MB32(0x24) = encoder.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT];
    MB32(0x28) = encoder.pulse_period_us[ROBOT_WHEEL_ENCODER_LEFT];
    MB32(0x2C) = encoder.pulse_period_us[ROBOT_WHEEL_ENCODER_RIGHT];
    MB32(0x30) = encoder.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_LEFT];
    MB32(0x34) = encoder.last_edge_timestamp_us[ROBOT_WHEEL_ENCODER_RIGHT];
    MB32(0x38) = (uint32_t)htim5.ChannelState[0];
    MB32(0x3C) = TIM5->SR;
    MB32(0x40) = probe_faults;
    MB32(0x44) = TIM5->DIER;
    MB32(0x48) = TIM5->CCER;
    MB32(0x4C) = TIM5->CR1;
    MB32(0x50) = NVIC_ISER1;
    MB32(0x54) = (uint32_t)htim5.ChannelState[1];
    MB32(0x58) = (uint32_t)htim5.Channel;
    MB32(0x5C) = (uint32_t)htim5.State;
    MB32(0x60) = encoder.capture_active;
    MB32(0x64) = encoder.initialized;
}

int main(void)
{
    MB32(0x04) = 0U;
    MB32(0x20) = MB32(0x24) = MB32(0x28) = MB32(0x2C) = 0U;
    MB32(0x30) = MB32(0x34) = MB32(0x38) = MB32(0x3C) = MB32(0x40) = 0U;

    configure_tim5_and_tim2();
    prepare_tim5_hal_handle();
    init_status = RobotWheelEncoder_Init(&encoder, &htim5);
    if ((init_status == 0U) ||
        (htim5.ChannelState[0] != HAL_TIM_CHANNEL_STATE_BUSY) ||
        (htim5.ChannelState[1] != HAL_TIM_CHANNEL_STATE_BUSY) ||
        ((TIM5->DIER & 0x6U) != 0x6U) ||
        ((TIM5->CCER & 0x33U) != 0x33U) ||
        ((TIM5->CR1 & 0x1U) == 0U)) {
        MB32(0x04) = 0xE002FFFFU;
        for (;;) __asm volatile ("wfi");
    }

    MB32(0x08) = RCC_AHB1ENR;
    MB32(0x0C) = RCC_APB1ENR;
    MB32(0x10) = GPIOA_MODER;
    MB32(0x14) = GPIOA_AFRL;
    MB32(0x18) = TIM5->PSC;
    MB32(0x1C) = TIM5->CCMR1;
    MB32(0x44) = TIM5->DIER;
    MB32(0x48) = TIM5->CCER;
    MB32(0x4C) = TIM5->CR1;
    MB32(0x50) = NVIC_ISER1;
    MB32(0x04) = 0xE0020001U;

    for (;;) {
        publish_state();
        if ((encoder.pulse_count[ROBOT_WHEEL_ENCODER_LEFT] >= 2U) &&
            (encoder.pulse_count[ROBOT_WHEEL_ENCODER_RIGHT] >= 2U)) {
            /*
             * Exercise production encoder teardown through real
             * HAL_TIM_IC_Stop_IT() for both channels.
             */
            RobotWheelEncoder_DeInit(&encoder);
            publish_after_deinit();
            MB32(0x04) = 0xE0020002U;
            for (;;) __asm volatile ("wfi");
        }
        __asm volatile ("wfi");
    }
}
