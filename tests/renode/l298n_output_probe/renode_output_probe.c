#include <stdint.h>

#define REG32(address) (*(volatile uint32_t *)(address))

#define RCC_AHB1ENR   REG32(0x40023830U)
#define RCC_APB1ENR   REG32(0x40023840U)
#define RCC_APB2ENR   REG32(0x40023844U)

#define GPIOA_MODER   REG32(0x40020000U)
#define GPIOA_AFRL    REG32(0x40020020U)
#define GPIOA_AFRH    REG32(0x40020024U)
#define GPIOB_MODER   REG32(0x40020400U)
#define GPIOB_ODR     REG32(0x40020414U)
#define GPIOB_BSRR    REG32(0x40020418U)

#define TIM1_CR1      REG32(0x40010000U)
#define TIM1_CCMR1    REG32(0x40010018U)
#define TIM1_CCER     REG32(0x40010020U)
#define TIM1_CNT      REG32(0x40010024U)
#define TIM1_PSC      REG32(0x40010028U)
#define TIM1_ARR      REG32(0x4001002CU)
#define TIM1_CCR1     REG32(0x40010034U)
#define TIM1_BDTR     REG32(0x40010044U)

#define TIM3_CR1      REG32(0x40000400U)
#define TIM3_CCMR1    REG32(0x40000418U)
#define TIM3_CCER     REG32(0x40000420U)
#define TIM3_CNT      REG32(0x40000424U)
#define TIM3_PSC      REG32(0x40000428U)
#define TIM3_ARR      REG32(0x4000042CU)
#define TIM3_CCR2     REG32(0x40000438U)

/* Robot Framework mailbox in SRAM: command at +0, result at +4. */
#define MAILBOX_COMMAND REG32(0x20000000U)
#define MAILBOX_RESULT  REG32(0x20000004U)

enum {
    CMD_NONE = 0U,
    CMD_INIT_SAFE = 1U,
    CMD_FORWARD = 2U,
    CMD_REVERSE = 3U,
    CMD_STOP = 4U
};

enum {
    RESULT_BOOTED = 0xB0070001U,
    RESULT_INIT_SAFE = 0xB0070002U,
    RESULT_FORWARD = 0xB0070003U,
    RESULT_REVERSE = 0xB0070004U,
    RESULT_STOP = 0xB0070005U,
    RESULT_BAD_COMMAND = 0xB00700FFU
};

static void configure_gpio_and_timers(void)
{
    /* Enable GPIOA/GPIOB and TIM1/TIM3 clocks. No PLL or RCC clock-tree setup. */
    RCC_AHB1ENR |= (1U << 0) | (1U << 1);
    RCC_APB2ENR |= (1U << 0);
    RCC_APB1ENR |= (1U << 1);
    (void)RCC_AHB1ENR;
    (void)RCC_APB2ENR;
    (void)RCC_APB1ENR;

    /* PB12..PB15 are push-pull direction outputs, initially low. */
    GPIOB_MODER = (GPIOB_MODER & ~(0xFFU << 24)) | (0x55U << 24);
    GPIOB_BSRR = (0xFU << (12U + 16U));

    /* PA8 = AF1 TIM1_CH1, PA7 = AF2 TIM3_CH2. */
    GPIOA_MODER = (GPIOA_MODER & ~((3U << 16) | (3U << 14))) |
                  (2U << 16) | (2U << 14);
    GPIOA_AFRH = (GPIOA_AFRH & ~(0xFU << 0)) | (1U << 0);
    GPIOA_AFRL = (GPIOA_AFRL & ~(0xFU << 28)) | (2U << 28);

    /* TIM1 CH1: PSC=167, ARR=999, PWM mode 1, output initially disabled. */
    TIM1_CR1 = 0U;
    TIM1_PSC = 167U;
    TIM1_ARR = 999U;
    TIM1_CCR1 = 0U;
    TIM1_CCMR1 = (TIM1_CCMR1 & ~0xFFU) | (6U << 4) | (1U << 3);
    TIM1_CCER &= ~1U;
    TIM1_BDTR &= ~(1U << 15);
    TIM1_CNT = 0U;

    /* TIM3 CH2: PSC=83, ARR=999, PWM mode 1, output initially disabled. */
    TIM3_CR1 = 0U;
    TIM3_PSC = 83U;
    TIM3_ARR = 999U;
    TIM3_CCR2 = 0U;
    TIM3_CCMR1 = (TIM3_CCMR1 & ~(0xFFU << 8)) |
                 (6U << 12) | (1U << 11);
    TIM3_CCER &= ~(1U << 4);
    TIM3_CNT = 0U;
}

static void set_direction(uint8_t reverse)
{
    uint32_t set_mask = reverse ? ((1U << 13) | (1U << 15))
                                : ((1U << 12) | (1U << 14));
    uint32_t reset_mask = reverse ? ((1U << 12) | (1U << 14))
                                  : ((1U << 13) | (1U << 15));
    GPIOB_BSRR = set_mask | (reset_mask << 16);
}

static void apply_duty(uint16_t duty_permille)
{
    uint32_t compare = ((1000U * duty_permille) + 500U) / 1000U;
    TIM1_CCR1 = compare;
    TIM3_CCR2 = compare;
    TIM1_CCER |= 1U;
    TIM3_CCER |= (1U << 4);
    TIM1_BDTR |= (1U << 15);
    TIM1_CR1 |= 1U;
    TIM3_CR1 |= 1U;
}

static void stop_outputs(void)
{
    TIM1_CCR1 = 0U;
    TIM3_CCR2 = 0U;
    TIM1_CCER &= ~1U;
    TIM3_CCER &= ~(1U << 4);
    TIM1_BDTR &= ~(1U << 15);
    TIM1_CR1 &= ~1U;
    TIM3_CR1 &= ~1U;
    GPIOB_BSRR = 0xF0000000U;
}

int main(void)
{
    uint32_t last_command = CMD_NONE;
    configure_gpio_and_timers();
    MAILBOX_RESULT = RESULT_BOOTED;

    for (;;) {
        uint32_t command = MAILBOX_COMMAND;
        if ((command == CMD_NONE) || (command == last_command))
            continue;

        last_command = command;
        switch (command) {
        case CMD_INIT_SAFE:
            stop_outputs();
            MAILBOX_RESULT = RESULT_INIT_SAFE;
            break;
        case CMD_FORWARD:
            set_direction(0U);
            apply_duty(200U);
            MAILBOX_RESULT = RESULT_FORWARD;
            break;
        case CMD_REVERSE:
            stop_outputs();
            set_direction(1U);
            apply_duty(200U);
            MAILBOX_RESULT = RESULT_REVERSE;
            break;
        case CMD_STOP:
            stop_outputs();
            MAILBOX_RESULT = RESULT_STOP;
            break;
        default:
            stop_outputs();
            MAILBOX_RESULT = RESULT_BAD_COMMAND;
            break;
        }
    }
}
