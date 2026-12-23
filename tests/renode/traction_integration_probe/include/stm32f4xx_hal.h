#ifndef RENODE_TRACTION_STM32F4XX_HAL_H
#define RENODE_TRACTION_STM32F4XX_HAL_H
#include <stdint.h>
#include <stddef.h>
typedef struct {
 volatile uint32_t CR1,CR2,SMCR,DIER,SR,EGR,CCMR1,CCMR2,CCER,CNT,PSC,ARR,RCR,CCR1,CCR2,CCR3,CCR4,BDTR,DCR,DMAR,OR;
} TIM_TypeDef;
typedef struct { volatile uint32_t MODER,OTYPER,OSPEEDR,PUPDR,IDR,ODR,BSRR,LCKR,AFR[2]; } GPIO_TypeDef;
typedef enum { HAL_OK=0, HAL_ERROR=1, HAL_BUSY=2, HAL_TIMEOUT=3 } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET=0, GPIO_PIN_SET=1 } GPIO_PinState;
typedef enum { HAL_TIM_ACTIVE_CHANNEL_CLEARED=0,HAL_TIM_ACTIVE_CHANNEL_1=1,HAL_TIM_ACTIVE_CHANNEL_2=2,HAL_TIM_ACTIVE_CHANNEL_3=4,HAL_TIM_ACTIVE_CHANNEL_4=8 } HAL_TIM_ActiveChannel;
typedef struct { TIM_TypeDef *Instance; HAL_TIM_ActiveChannel Channel; } TIM_HandleTypeDef;
#define TIM1 ((TIM_TypeDef*)0x40010000U)
#define TIM2 ((TIM_TypeDef*)0x40000000U)
#define TIM3 ((TIM_TypeDef*)0x40000400U)
#define TIM5 ((TIM_TypeDef*)0x40000C00U)
#define GPIOA ((GPIO_TypeDef*)0x40020000U)
#define GPIOB ((GPIO_TypeDef*)0x40020400U)
#define GPIO_PIN_12 (1U<<12)
#define GPIO_PIN_13 (1U<<13)
#define GPIO_PIN_14 (1U<<14)
#define GPIO_PIN_15 (1U<<15)
#define TIM_CHANNEL_1 0x00000000U
#define TIM_CHANNEL_2 0x00000004U
#define TIM_CHANNEL_3 0x00000008U
#define TIM_CHANNEL_4 0x0000000CU
#define HAL_TIM_ACTIVE_CHANNEL_1 0x01U
#define HAL_TIM_ACTIVE_CHANNEL_2 0x02U
#define HAL_TIM_ACTIVE_CHANNEL_3 0x04U
#define HAL_TIM_ACTIVE_CHANNEL_4 0x08U
#define __HAL_TIM_GET_COUNTER(h) ((h)->Instance->CNT)
#define __HAL_TIM_GET_AUTORELOAD(h) ((h)->Instance->ARR)
#define __HAL_TIM_SET_COMPARE(h,ch,v) do { if((ch)==TIM_CHANNEL_1)(h)->Instance->CCR1=(v); else if((ch)==TIM_CHANNEL_2)(h)->Instance->CCR2=(v); else if((ch)==TIM_CHANNEL_3)(h)->Instance->CCR3=(v); else (h)->Instance->CCR4=(v); } while(0)
#define __HAL_TIM_GET_COMPARE(h,ch) (((ch)==TIM_CHANNEL_1)?(h)->Instance->CCR1:((ch)==TIM_CHANNEL_2)?(h)->Instance->CCR2:((ch)==TIM_CHANNEL_3)?(h)->Instance->CCR3:(h)->Instance->CCR4)
static inline uint32_t __get_PRIMASK(void){uint32_t v;__asm volatile("mrs %0, primask":"=r"(v));return v;}
static inline void __disable_irq(void){__asm volatile("cpsid i":::"memory");}
static inline void __enable_irq(void){__asm volatile("cpsie i":::"memory");}
void HAL_GPIO_WritePin(GPIO_TypeDef*,uint16_t,GPIO_PinState);
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef*,uint32_t);
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef*,uint32_t);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef*,uint32_t);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef*,uint32_t);
void HAL_TIM_IRQHandler(TIM_HandleTypeDef*);
uint32_t HAL_TIM_GetActiveChannel(TIM_HandleTypeDef*);
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef*,uint32_t);
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef*);
#endif
