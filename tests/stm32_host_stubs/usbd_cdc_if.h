#ifndef STM32_HOST_TEST_USBD_CDC_IF_H
#define STM32_HOST_TEST_USBD_CDC_IF_H

#include <stdint.h>

#define USBD_OK   0U
#define USBD_BUSY 1U

uint8_t CDC_Transmit_FS(uint8_t *buffer, uint16_t length);
uint8_t CDC_TxReady(void);
uint16_t CDC_Read(uint8_t *buffer, uint16_t capacity);
uint8_t CDC_TakeRxOverflow(void);

#endif
