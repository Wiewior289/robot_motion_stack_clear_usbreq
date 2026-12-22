#ifndef RENODE_STM32F4XX_HAL_H
#define RENODE_STM32F4XX_HAL_H

/*
 * Test-only subset of the STM32F4 HAL public ABI.
 *
 * Keep register structures and the TIM handle prefix/layout compatible with
 * the STM32CubeF4 headers used by this repository. HAL functions are mocked
 * by renode_output_probe.c; this is not a replacement vendor HAL.
 */
#include <stddef.h>
#include <stdint.h>

typedef struct {
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t OSPEEDR;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t LCKR;
    volatile uint32_t AFR[2];
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t SMCR;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CCMR1;
    volatile uint32_t CCMR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint32_t RCR;
    volatile uint32_t CCR1;
    volatile uint32_t CCR2;
    volatile uint32_t CCR3;
    volatile uint32_t CCR4;
    volatile uint32_t BDTR;
    volatile uint32_t DCR;
    volatile uint32_t DMAR;
    volatile uint32_t OR;
} TIM_TypeDef;

typedef enum {
    HAL_OK = 0x00U,
    HAL_ERROR = 0x01U,
    HAL_BUSY = 0x02U,
    HAL_TIMEOUT = 0x03U
} HAL_StatusTypeDef;

typedef enum {
    HAL_UNLOCKED = 0x00U,
    HAL_LOCKED = 0x01U
} HAL_LockTypeDef;

typedef enum {
    GPIO_PIN_RESET = 0U,
    GPIO_PIN_SET = 1U
} GPIO_PinState;

typedef struct {
    uint32_t Prescaler;
    uint32_t CounterMode;
    uint32_t Period;
    uint32_t ClockDivision;
    uint32_t RepetitionCounter;
    uint32_t AutoReloadPreload;
} TIM_Base_InitTypeDef;

typedef enum {
    HAL_TIM_STATE_RESET = 0x00U,
    HAL_TIM_STATE_READY = 0x01U,
    HAL_TIM_STATE_BUSY = 0x02U,
    HAL_TIM_STATE_TIMEOUT = 0x03U,
    HAL_TIM_STATE_ERROR = 0x04U
} HAL_TIM_StateTypeDef;

typedef enum {
    HAL_TIM_CHANNEL_STATE_RESET = 0x00U,
    HAL_TIM_CHANNEL_STATE_READY = 0x01U,
    HAL_TIM_CHANNEL_STATE_BUSY = 0x02U
} HAL_TIM_ChannelStateTypeDef;

typedef enum {
    HAL_TIM_DMABURST_STATE_RESET = 0x00U,
    HAL_TIM_DMABURST_STATE_READY = 0x01U,
    HAL_TIM_DMABURST_STATE_BUSY = 0x02U
} HAL_TIM_DMABurstStateTypeDef;

typedef enum {
    HAL_TIM_ACTIVE_CHANNEL_1 = 0x01U,
    HAL_TIM_ACTIVE_CHANNEL_2 = 0x02U,
    HAL_TIM_ACTIVE_CHANNEL_3 = 0x04U,
    HAL_TIM_ACTIVE_CHANNEL_4 = 0x08U,
    HAL_TIM_ACTIVE_CHANNEL_CLEARED = 0x00U
} HAL_TIM_ActiveChannel;

/* USE_HAL_TIM_REGISTER_CALLBACKS=0 layout from STM32CubeF4. */
typedef struct {
    TIM_TypeDef *Instance;
    TIM_Base_InitTypeDef Init;
    HAL_TIM_ActiveChannel Channel;
    void *hdma[7];
    HAL_LockTypeDef Lock;
    volatile HAL_TIM_StateTypeDef State;
    volatile HAL_TIM_ChannelStateTypeDef ChannelState[4];
    volatile HAL_TIM_ChannelStateTypeDef ChannelNState[4];
    HAL_TIM_DMABurstStateTypeDef DMABurstState;
} TIM_HandleTypeDef;

#define GPIOA ((GPIO_TypeDef *)0x40020000U)
#define GPIOB ((GPIO_TypeDef *)0x40020400U)
#define TIM1  ((TIM_TypeDef *)0x40010000U)
#define TIM3  ((TIM_TypeDef *)0x40000400U)

#define GPIO_PIN_12 ((uint16_t)0x1000U)
#define GPIO_PIN_13 ((uint16_t)0x2000U)
#define GPIO_PIN_14 ((uint16_t)0x4000U)
#define GPIO_PIN_15 ((uint16_t)0x8000U)

#define TIM_CHANNEL_1 0x00000000U
#define TIM_CHANNEL_2 0x00000004U
#define TIM_CHANNEL_3 0x00000008U
#define TIM_CHANNEL_4 0x0000000CU

#define __HAL_TIM_GET_AUTORELOAD(handle) ((handle)->Instance->ARR)
#define __HAL_TIM_SET_COMPARE(handle, channel, value) do { \
    if ((channel) == TIM_CHANNEL_1) (handle)->Instance->CCR1 = (value); \
    else if ((channel) == TIM_CHANNEL_2) (handle)->Instance->CCR2 = (value); \
    else if ((channel) == TIM_CHANNEL_3) (handle)->Instance->CCR3 = (value); \
    else if ((channel) == TIM_CHANNEL_4) (handle)->Instance->CCR4 = (value); \
} while (0U)

/* Compile-time checks against STM32F405 register and HAL-handle layout. */
_Static_assert(offsetof(GPIO_TypeDef, BSRR) == 0x18U, "GPIO BSRR offset");
_Static_assert(offsetof(GPIO_TypeDef, AFR[0]) == 0x20U, "GPIO AFRL offset");
_Static_assert(offsetof(TIM_TypeDef, CCER) == 0x20U, "TIM CCER offset");
_Static_assert(offsetof(TIM_TypeDef, ARR) == 0x2CU, "TIM ARR offset");
_Static_assert(offsetof(TIM_TypeDef, CCR1) == 0x34U, "TIM CCR1 offset");
_Static_assert(offsetof(TIM_TypeDef, CCR2) == 0x38U, "TIM CCR2 offset");
_Static_assert(offsetof(TIM_TypeDef, BDTR) == 0x44U, "TIM BDTR offset");
_Static_assert(offsetof(TIM_Base_InitTypeDef, Period) == 0x08U,
               "TIM Init.Period ABI offset");
_Static_assert(offsetof(TIM_HandleTypeDef, Init) == sizeof(void *),
               "TIM handle Init ABI offset");
_Static_assert(offsetof(TIM_HandleTypeDef, ChannelState) >
               offsetof(TIM_HandleTypeDef, State),
               "TIM handle channel state ABI order");

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *timer, uint32_t channel);

#endif /* RENODE_STM32F4XX_HAL_H */
