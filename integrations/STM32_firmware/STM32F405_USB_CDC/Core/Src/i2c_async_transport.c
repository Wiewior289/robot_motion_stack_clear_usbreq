#include "main.h"
#include "i2c_async_transport.h"

#include <string.h>

#define I2C_ASYNC_TIMEOUT_MS 30U

static I2C_HandleTypeDef *transport_i2c;
static uint8_t tx_buffer[I2C_ASYNC_MAX_TRANSFER];
static volatile I2CAsyncResult transport_result;
static uint32_t transfer_started_ms;
static uint32_t error_count;
static uint32_t timeout_count;

void I2CAsyncTransport_Init(I2C_HandleTypeDef *hi2c)
{
    transport_i2c = hi2c;
    transport_result = I2C_ASYNC_IDLE;
    transfer_started_ms = 0U;
    error_count = 0U;
    timeout_count = 0U;
}

uint8_t I2CAsyncTransport_Submit(uint16_t address_7bit,
                                 const uint8_t *data,
                                 uint16_t length)
{
    HAL_StatusTypeDef status;
    uint32_t primask;

    if ((transport_i2c == NULL) || (data == NULL) ||
        (length == 0U) || (length > I2C_ASYNC_MAX_TRANSFER) ||
        (address_7bit > 0x7FU))
        return 0U;

    primask = __get_PRIMASK();
    __disable_irq();

    if (transport_result != I2C_ASYNC_IDLE)
    {
        if (primask == 0U)
            __enable_irq();
        return 0U;
    }

    (void)memcpy(tx_buffer, data, length);
    transport_result = I2C_ASYNC_BUSY;
    transfer_started_ms = HAL_GetTick();

    if (primask == 0U)
        __enable_irq();

    status = HAL_I2C_Master_Transmit_IT(transport_i2c,
                                        (uint16_t)(address_7bit << 1),
                                        tx_buffer,
                                        length);
    if (status != HAL_OK)
    {
        primask = __get_PRIMASK();
        __disable_irq();
        if (transport_result == I2C_ASYNC_BUSY)
        {
            transport_result = I2C_ASYNC_ERROR;
            error_count++;
        }
        if (primask == 0U)
            __enable_irq();
        return 0U;
    }
    return 1U;
}

void I2CAsyncTransport_Service(void)
{
    uint32_t primask;

    if ((transport_result != I2C_ASYNC_BUSY) ||
        ((uint32_t)(HAL_GetTick() - transfer_started_ms) <= I2C_ASYNC_TIMEOUT_MS))
        return;

    primask = __get_PRIMASK();
    __disable_irq();
    if (transport_result == I2C_ASYNC_BUSY)
    {
        /*
         * Do not release the bus or reuse tx_buffer while HAL may still own it.
         * Mark a terminal timeout; LCD will stop issuing requests. A board-
         * specific bus recovery can be added later without touching callers.
         */
        transport_result = I2C_ASYNC_ERROR;
        timeout_count++;
        error_count++;
    }
    if (primask == 0U)
        __enable_irq();
}

I2CAsyncResult I2CAsyncTransport_GetResult(void)
{
    return transport_result;
}

void I2CAsyncTransport_AcknowledgeResult(void)
{
    uint32_t primask;

    primask = __get_PRIMASK();
    __disable_irq();
    if ((transport_result == I2C_ASYNC_COMPLETE) ||
        (transport_result == I2C_ASYNC_ERROR))
        transport_result = I2C_ASYNC_IDLE;
    if (primask == 0U)
        __enable_irq();
}

uint32_t I2CAsyncTransport_ErrorCount(void)
{
    return error_count;
}

uint32_t I2CAsyncTransport_TimeoutCount(void)
{
    return timeout_count;
}

void I2CAsyncTransport_OnTxComplete(I2C_HandleTypeDef *hi2c)
{
    if ((hi2c == transport_i2c) && (transport_result == I2C_ASYNC_BUSY))
        transport_result = I2C_ASYNC_COMPLETE;
}

void I2CAsyncTransport_OnError(I2C_HandleTypeDef *hi2c)
{
    if ((hi2c == transport_i2c) && (transport_result == I2C_ASYNC_BUSY))
    {
        transport_result = I2C_ASYNC_ERROR;
        error_count++;
    }
}

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2CAsyncTransport_OnTxComplete(hi2c);
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    I2CAsyncTransport_OnError(hi2c);
}
