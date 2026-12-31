#ifndef I2C_ASYNC_TRANSPORT_H
#define I2C_ASYNC_TRANSPORT_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define I2C_ASYNC_MAX_TRANSFER 32U

typedef enum
{
    I2C_ASYNC_IDLE = 0U,
    I2C_ASYNC_BUSY,
    I2C_ASYNC_COMPLETE,
    I2C_ASYNC_ERROR,
    I2C_ASYNC_RECOVERING,
    I2C_ASYNC_WAIT_BUS_IDLE
} I2CAsyncResult;

void I2CAsyncTransport_Init(I2C_HandleTypeDef *hi2c);
uint8_t I2CAsyncTransport_Submit(uint16_t address_7bit,
                                 const uint8_t *data,
                                 uint16_t length);
I2CAsyncResult I2CAsyncTransport_GetResult(void);
/*
 * Advances at most one bounded transport/recovery state per call.
 * The application owns this low-priority service independently of the LCD
 * renderer so a disabled/faulted display cannot stop I2C recovery.
 */
void I2CAsyncTransport_AcknowledgeResult(void);
uint32_t I2CAsyncTransport_ErrorCount(void);
uint32_t I2CAsyncTransport_TimeoutCount(void);
uint32_t I2CAsyncTransport_RecoveryCount(void);
void I2CAsyncTransport_Service(void);

/* Called only by the HAL completion/error callbacks. */
void I2CAsyncTransport_OnTxComplete(I2C_HandleTypeDef *hi2c);
void I2CAsyncTransport_OnError(I2C_HandleTypeDef *hi2c);

#ifdef __cplusplus
}
#endif
#endif
