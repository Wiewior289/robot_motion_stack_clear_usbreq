#ifndef RENODE_STM32F4XX_HAL_H
#define RENODE_STM32F4XX_HAL_H
#include <stdint.h>

typedef struct {
    volatile uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2];
} GPIO_TypeDef;
typedef struct {
    volatile uint32_t CR1, CR2, SMCR, DIER, SR, EGR, CCMR1, CCMR2, CCER;
    volatile uint32_t CNT, PSC, ARR, RCR, CCR1, CCR2, CCR3, CCR4, BDTR;
} TIM_TypeDef;
typedef struct { TIM_TypeDef *Instance; struct { uint32_t Period; } Init; } TIM_HandleTypeDef;
typedef enum { GPIO_PIN_RESET=0, GPIO_PIN_SET=1 } GPIO_PinState;
#define GPIOA ((GPIO_TypeDef *)0x40020000U)
#define GPIOB ((GPIO_TypeDef *)0x40020400U)
#define TIM1 ((TIM_TypeDef *)0x40010000U)
#define TIM3 ((TIM_TypeDef *)0x40000400U)
#define TIM_CHANNEL_1 0x00000000U
#define TIM_CHANNEL_2 0x00000004U
#define TIM_CHANNEL_3 0x00000008U
#define TIM_CHANNEL_4 0x0000000CU
#define HAL_OK 0U
#define HAL_ERROR 1U
#define __HAL_TIM_GET_AUTORELOAD(h) ((h)->Instance->ARR)
#define __HAL_TIM_SET_COMPARE(h,ch,val) do { \
    if ((ch)==TIM_CHANNEL_1) (h)->Instance->CCR1=(val); \
    else if ((ch)==TIM_CHANNEL_2) (h)->Instance->CCR2=(val); \
    else if ((ch)==TIM_CHANNEL_3) (h)->Instance->CCR3=(val); \
    else if ((ch)==TIM_CHANNEL_4) (h)->Instance->CCR4=(val); \
} while (0)
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
uint32_t HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel);
uint32_t HAL_TIM_PWM_Stop(TIM_HandleTypeDef *timer, uint32_t channel);
#endif
