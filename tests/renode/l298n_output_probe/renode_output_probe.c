#include <stdint.h>
#include <stddef.h>
#include "robot_l298n_drive.h"

/* Minimal freestanding C runtime support required by unchanged production sources. */
void *memset(void *destination, int value, size_t count)
{
    unsigned char *bytes = (unsigned char *)destination;
    for (size_t i = 0U; i < count; ++i)
        bytes[i] = (unsigned char)value;
    return destination;
}

#define REG32(address) (*(volatile uint32_t *)(address))
#define RCC_AHB1ENR REG32(0x40023830U)
#define RCC_APB1ENR REG32(0x40023840U)
#define RCC_APB2ENR REG32(0x40023844U)
#define GPIOA_MODER REG32(0x40020000U)
#define GPIOA_AFRL REG32(0x40020020U)
#define GPIOA_AFRH REG32(0x40020024U)
#define GPIOB_MODER REG32(0x40020400U)
#define TIM1_CR1 REG32(0x40010000U)
#define TIM1_CCMR1 REG32(0x40010018U)
#define TIM1_CCER REG32(0x40010020U)
#define TIM1_PSC REG32(0x40010028U)
#define TIM1_ARR REG32(0x4001002CU)
#define TIM1_CCR1 REG32(0x40010034U)
#define TIM1_BDTR REG32(0x40010044U)
#define TIM3_CR1 REG32(0x40000400U)
#define TIM3_CCMR1 REG32(0x40000418U)
#define TIM3_CCER REG32(0x40000420U)
#define TIM3_PSC REG32(0x40000428U)
#define TIM3_ARR REG32(0x4000042CU)
#define TIM3_CCR2 REG32(0x40000438U)
#define MAILBOX_COMMAND REG32(0x20000000U)
#define MAILBOX_RESULT REG32(0x20000004U)
#define MAILBOX_DIAG_TIM1_ARR REG32(0x20000008U)
#define MAILBOX_DIAG_TIM3_ARR REG32(0x2000000CU)
#define MAILBOX_DIAG_LEFT_PWM_INIT REG32(0x20000010U)
#define MAILBOX_DIAG_RIGHT_PWM_INIT REG32(0x20000014U)

enum { CMD_NONE=0U, CMD_INIT=1U, CMD_FORWARD=2U, CMD_REVERSE=3U,
       CMD_BRAKE=4U, CMD_STOP=5U, CMD_BAD_DUTY=6U };
enum { BOOT=0xB0070001U, INIT=0xB0070002U, FORWARD=0xB0070003U,
       REVERSE=0xB0070004U, BRAKE=0xB0070005U, STOP=0xB0070006U,
       BAD_DUTY=0xB0070007U, ERROR=0xB00700FFU };

static TIM_HandleTypeDef left_timer = {
    .Instance = TIM1,
    .Init = { .Period = 999U },
    .State = HAL_TIM_STATE_READY,
    .ChannelState = {
        HAL_TIM_CHANNEL_STATE_READY, HAL_TIM_CHANNEL_STATE_READY,
        HAL_TIM_CHANNEL_STATE_READY, HAL_TIM_CHANNEL_STATE_READY
    }
};
static TIM_HandleTypeDef right_timer = {
    .Instance = TIM3,
    .Init = { .Period = 999U },
    .State = HAL_TIM_STATE_READY,
    .ChannelState = {
        HAL_TIM_CHANNEL_STATE_READY, HAL_TIM_CHANNEL_STATE_READY,
        HAL_TIM_CHANNEL_STATE_READY, HAL_TIM_CHANNEL_STATE_READY
    }
};
static RobotL298nDrive drive;

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    uint32_t set = (state == GPIO_PIN_SET) ? pin : 0U;
    uint32_t reset = (state == GPIO_PIN_RESET) ? ((uint32_t)pin << 16) : 0U;
    port->BSRR = set | reset;
}
static int timer_channel_index(uint32_t channel)
{
    switch (channel) {
    case TIM_CHANNEL_1: return 0;
    case TIM_CHANNEL_2: return 1;
    case TIM_CHANNEL_3: return 2;
    case TIM_CHANNEL_4: return 3;
    default: return -1;
    }
}

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel)
{
    int index = timer_channel_index(channel);
    if ((timer == NULL) || (timer->Instance == NULL) || (index < 0))
        return HAL_ERROR;
    if (timer->ChannelState[index] != HAL_TIM_CHANNEL_STATE_READY)
        return HAL_ERROR;

    timer->ChannelState[index] = HAL_TIM_CHANNEL_STATE_BUSY;
    timer->Instance->CCER |= (1U << ((uint32_t)index * 4U));
    if (timer->Instance == TIM1)
        timer->Instance->BDTR |= (1U << 15);
    timer->Instance->CR1 |= 1U;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *timer, uint32_t channel)
{
    int index = timer_channel_index(channel);
    if ((timer == NULL) || (timer->Instance == NULL) || (index < 0))
        return HAL_ERROR;

    timer->Instance->CCER &= ~(1U << ((uint32_t)index * 4U));
    if (timer->Instance == TIM1)
        timer->Instance->BDTR &= ~(1U << 15);
    timer->Instance->CR1 &= ~1U;
    timer->ChannelState[index] = HAL_TIM_CHANNEL_STATE_READY;
    return HAL_OK;
}

static void configure_target(void)
{
    RCC_AHB1ENR |= 3U;
    RCC_APB2ENR |= 1U;
    RCC_APB1ENR |= 2U;
    (void)RCC_AHB1ENR; (void)RCC_APB2ENR; (void)RCC_APB1ENR;
    GPIOB->MODER = (GPIOB->MODER & ~(0xFFU << 24)) | (0x55U << 24);
    GPIOA_MODER = (GPIOA_MODER & ~((3U << 16) | (3U << 14))) |
                  (2U << 16) | (2U << 14);
    GPIOA_AFRH = (GPIOA_AFRH & ~0xFU) | 1U;
    GPIOA_AFRL = (GPIOA_AFRL & ~(0xFU << 28)) | (2U << 28);
    TIM1_CR1=0U; TIM1_PSC=167U; TIM1_ARR=999U; TIM1_CCR1=0U;
    TIM1_CCMR1=(TIM1_CCMR1 & ~0xFFU) | (6U<<4) | (1U<<3);
    TIM1_CCER=0U; TIM1_BDTR=0U;
    TIM3_CR1=0U; TIM3_PSC=83U; TIM3_ARR=999U; TIM3_CCR2=0U;
    TIM3_CCMR1=(TIM3_CCMR1 & ~(0xFFU<<8)) | (6U<<12) | (1U<<11);
    TIM3_CCER=0U;
}

static uint32_t initialize_drive(void)
{
    RobotL298nStatus status;
    RobotStm32PwmOutput left_probe;
    RobotStm32PwmOutput right_probe;
    RobotStm32PwmOutputStatus left_probe_status;
    RobotStm32PwmOutputStatus right_probe_status;

    /*
     * Diagnostic mailbox layout: TIM1 ARR, TIM3 ARR, left PWM init status, right PWM init status.\n     * Call the exact production PWM initializer
     * independently for each timer and publish its inputs/results.
     * This is test-only instrumentation; production sources remain unchanged.
     */
    MAILBOX_DIAG_TIM1_ARR = TIM1_ARR;
    MAILBOX_DIAG_TIM3_ARR = TIM3_ARR;
    left_probe_status = RobotStm32PwmOutput_Init(
        &left_probe, &left_timer, TIM_CHANNEL_1);
    right_probe_status = RobotStm32PwmOutput_Init(
        &right_probe, &right_timer, TIM_CHANNEL_2);
    MAILBOX_DIAG_LEFT_PWM_INIT = (uint32_t)left_probe_status;
    MAILBOX_DIAG_RIGHT_PWM_INIT = (uint32_t)right_probe_status;

    status = RobotL298nDrive_Init(&drive, &left_timer, TIM_CHANNEL_1,
                                  &right_timer, TIM_CHANNEL_2, 0U, 0U);
    if (status != ROBOT_L298N_OK)
        return 0xB0070100U | (uint32_t)status;

    status = RobotL298nDrive_StartZero(&drive);
    if (status != ROBOT_L298N_OK)
        return 0xB0070200U | (uint32_t)status;

    return INIT;
}

int main(void)
{
    uint32_t last=CMD_NONE;
    configure_target();
    MAILBOX_RESULT=BOOT;
    for (;;) {
        uint32_t command=MAILBOX_COMMAND;
        if (command==CMD_NONE || command==last) continue;
        last=command;
        switch(command) {
        case CMD_INIT:
            MAILBOX_RESULT=initialize_drive();
            break;
        case CMD_FORWARD:
            if (RobotL298nDrive_PrepareDirection(&drive,ROBOT_L298N_WHEEL_LEFT,1)!=ROBOT_L298N_OK ||
                RobotL298nDrive_PrepareDirection(&drive,ROBOT_L298N_WHEEL_RIGHT,1)!=ROBOT_L298N_OK ||
                RobotL298nDrive_SetWheel(&drive,ROBOT_L298N_WHEEL_LEFT,200)!=ROBOT_L298N_OK ||
                RobotL298nDrive_SetWheel(&drive,ROBOT_L298N_WHEEL_RIGHT,200)!=ROBOT_L298N_OK)
                MAILBOX_RESULT=ERROR;
            else MAILBOX_RESULT=FORWARD;
            break;
        case CMD_REVERSE:
            if (RobotL298nDrive_Coast(&drive,ROBOT_L298N_WHEEL_LEFT)!=ROBOT_L298N_OK ||
                RobotL298nDrive_Coast(&drive,ROBOT_L298N_WHEEL_RIGHT)!=ROBOT_L298N_OK ||
                RobotL298nDrive_PrepareDirection(&drive,ROBOT_L298N_WHEEL_LEFT,-1)!=ROBOT_L298N_OK ||
                RobotL298nDrive_PrepareDirection(&drive,ROBOT_L298N_WHEEL_RIGHT,-1)!=ROBOT_L298N_OK ||
                RobotL298nDrive_SetWheel(&drive,ROBOT_L298N_WHEEL_LEFT,-200)!=ROBOT_L298N_OK ||
                RobotL298nDrive_SetWheel(&drive,ROBOT_L298N_WHEEL_RIGHT,-200)!=ROBOT_L298N_OK)
                MAILBOX_RESULT=ERROR;
            else MAILBOX_RESULT=REVERSE;
            break;
        case CMD_BRAKE:
            if (RobotL298nDrive_Brake(&drive,ROBOT_L298N_WHEEL_LEFT)!=ROBOT_L298N_OK ||
                RobotL298nDrive_Brake(&drive,ROBOT_L298N_WHEEL_RIGHT)!=ROBOT_L298N_OK)
                MAILBOX_RESULT=ERROR;
            else MAILBOX_RESULT=BRAKE;
            break;
        case CMD_STOP:
            if (RobotL298nDrive_Stop(&drive)!=ROBOT_L298N_OK) MAILBOX_RESULT=ERROR;
            else MAILBOX_RESULT=STOP;
            break;
        case CMD_BAD_DUTY:
            if (RobotL298nDrive_SetWheel(&drive,ROBOT_L298N_WHEEL_LEFT,1001)!=ROBOT_L298N_BAD_ARGUMENT)
                MAILBOX_RESULT=ERROR;
            else MAILBOX_RESULT=BAD_DUTY;
            break;
        default: (void)RobotL298nDrive_Stop(&drive); MAILBOX_RESULT=ERROR; break;
        }
    }
}
