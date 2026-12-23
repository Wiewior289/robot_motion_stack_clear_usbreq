#ifndef RENODE_TRACTION_IT_H
#define RENODE_TRACTION_IT_H
#include "stm32f4xx_hal.h"
typedef struct { uint32_t unused; } PCD_HandleTypeDef;
typedef struct { uint32_t unused; } I2C_HandleTypeDef;
void HAL_IncTick(void);
void HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef*);
void HAL_I2C_ER_IRQHandler(I2C_HandleTypeDef*);
void HAL_PCD_IRQHandler(PCD_HandleTypeDef*);
#endif
