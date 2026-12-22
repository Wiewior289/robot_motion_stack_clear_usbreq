#ifndef RENODE_PROBE_MAIN_H
#define RENODE_PROBE_MAIN_H
#include "stm32f4xx_hal.h"
#define TRACTION_IN1_GPIO_Port GPIOB
#define TRACTION_IN2_GPIO_Port GPIOB
#define TRACTION_IN3_GPIO_Port GPIOB
#define TRACTION_IN4_GPIO_Port GPIOB
#define TRACTION_IN1_Pin (1U << 12)
#define TRACTION_IN2_Pin (1U << 13)
#define TRACTION_IN3_Pin (1U << 14)
#define TRACTION_IN4_Pin (1U << 15)
#endif
