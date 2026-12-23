#ifndef RENODE_TIM5_IRQ_MAIN_H
#define RENODE_TIM5_IRQ_MAIN_H
#include "stm32f4xx_hal.h"
typedef struct { uint32_t opaque; } PCD_HandleTypeDef;
typedef struct { uint32_t opaque; } I2C_HandleTypeDef;
extern PCD_HandleTypeDef hpcd_USB_OTG_FS;
extern I2C_HandleTypeDef hi2c2;
void HAL_IncTick(void);
void HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef *h);
void HAL_I2C_ER_IRQHandler(I2C_HandleTypeDef *h);
void HAL_PCD_IRQHandler(PCD_HandleTypeDef *h);
#endif
