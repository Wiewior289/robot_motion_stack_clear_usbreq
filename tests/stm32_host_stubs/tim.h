#ifndef TIM_H
#define TIM_H
#include "stm32f4xx_hal.h"
extern TIM_HandleTypeDef htim2;
extern TIM_TypeDef g_tim2_instance;
#define TIM2 (&g_tim2_instance)
#endif
