#ifndef RENODE_TIM5_IRQ_MAIN_H
#define RENODE_TIM5_IRQ_MAIN_H

#include <stm32f4xx_hal.h>

/* Unused peripheral handles referenced by non-TIM vectors in the production
 * interrupt translation unit. Their handlers are not selected by this probe's
 * vector table, but the object definitions keep the test link self-contained.
 */
extern PCD_HandleTypeDef hpcd_USB_OTG_FS;
extern I2C_HandleTypeDef hi2c2;

#endif
