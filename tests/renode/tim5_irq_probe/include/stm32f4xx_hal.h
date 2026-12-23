#ifndef RENODE_TIM5_IRQ_STM32F4XX_HAL_H
#define RENODE_TIM5_IRQ_STM32F4XX_HAL_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    volatile uint32_t CR1, CR2, SMCR, DIER, SR, EGR, CCMR1, CCMR2;
    volatile uint32_t CCER, CNT, PSC, ARR, RCR, CCR1, CCR2, CCR3, CCR4;
    volatile uint32_t BDTR, DCR, DMAR, OR;
} TIM_TypeDef;

typedef enum { HAL_OK=0, HAL_ERROR=1, HAL_BUSY=2, HAL_TIMEOUT=3 } HAL_StatusTypeDef;
typedef enum {
    HAL_TIM_ACTIVE_CHANNEL_CLEARED=0,
    HAL_TIM_ACTIVE_CHANNEL_1=1,
    HAL_TIM_ACTIVE_CHANNEL_2=2,
    HAL_TIM_ACTIVE_CHANNEL_3=4,
    HAL_TIM_ACTIVE_CHANNEL_4=8
} HAL_TIM_ActiveChannel;
typedef struct {
    TIM_TypeDef *Instance;
    HAL_TIM_ActiveChannel Channel;
} TIM_HandleTypeDef;

#define TIM2 ((TIM_TypeDef *)0x40000000U)
#define TIM5 ((TIM_TypeDef *)0x40000C00U)
#define TIM_CHANNEL_1 0x00000000U
#define TIM_CHANNEL_2 0x00000004U
#define HAL_TIM_ACTIVE_CHANNEL_1 0x01U
#define HAL_TIM_ACTIVE_CHANNEL_2 0x02U
#define __HAL_TIM_GET_COUNTER(h) ((h)->Instance->CNT)

static inline uint32_t __get_PRIMASK(void) {
    uint32_t value;
    __asm volatile ("mrs %0, primask" : "=r"(value));
    return value;
}
static inline void __disable_irq(void) { __asm volatile ("cpsid i" ::: "memory"); }
static inline void __enable_irq(void) { __asm volatile ("cpsie i" ::: "memory"); }

HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef *h, uint32_t channel);
void HAL_TIM_IRQHandler(TIM_HandleTypeDef *h);
uint32_t HAL_TIM_GetActiveChannel(TIM_HandleTypeDef *h);
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t channel);
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h);

#endif
