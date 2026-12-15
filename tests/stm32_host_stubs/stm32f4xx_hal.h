#ifndef STM32F4XX_HAL_H
#define STM32F4XX_HAL_H
#include <stdint.h>
typedef struct
{
    volatile uint32_t CNT;
    volatile uint32_t ARR;
} TIM_TypeDef;
typedef struct TIM_HandleTypeDef
{
    TIM_TypeDef *Instance;
} TIM_HandleTypeDef;
typedef struct GPIO_TypeDef
{
    volatile uint32_t ODR;
} GPIO_TypeDef;
typedef enum
{
    GPIO_PIN_RESET = 0,
    GPIO_PIN_SET = 1
} GPIO_PinState;
#define GPIO_PIN_0  (1U << 0)
#define GPIO_PIN_1  (1U << 1)
#define GPIO_PIN_2  (1U << 2)
#define GPIO_PIN_12 (1U << 12)
#define GPIO_PIN_13 (1U << 13)
#define GPIO_PIN_14 (1U << 14)
#define GPIO_PIN_15 (1U << 15)
#define GPIOB (&g_gpio_b)
#define TIM_CHANNEL_1 0x00000000U
#define __HAL_TIM_GET_COUNTER(htim) ((htim)->Instance->CNT)
extern GPIO_TypeDef g_gpio_b;
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
#endif
