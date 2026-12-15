#ifndef STM32F4XX_HAL_H
#define STM32F4XX_HAL_H
#include <stdint.h>
typedef struct
{
    volatile uint32_t CNT;
} TIM_TypeDef;
typedef struct TIM_HandleTypeDef
{
    TIM_TypeDef *Instance;
} TIM_HandleTypeDef;
#define __HAL_TIM_GET_COUNTER(htim) ((htim)->Instance->CNT)
#endif
