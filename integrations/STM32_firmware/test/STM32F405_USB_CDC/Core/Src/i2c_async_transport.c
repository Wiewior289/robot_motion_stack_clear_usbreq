#include "main.h"
#include "i2c_async_transport.h"

#include <string.h>

#define I2C_ASYNC_TIMEOUT_MS 30U

static I2C_HandleTypeDef *transport_i2c;
static uint8_t tx_buffer[I2C_ASYNC_MAX_TRANSFER];
static volatile I2CAsyncResult transport_result;
static volatile uint32_t error_count;
static volatile uint32_t timeout_count;
static volatile uint32_t recovery_count;
static uint32_t transfer_started_ms;
static uint16_t transfer_device_address;

static uint32_t lock_interrupts(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void restore_interrupts(uint32_t primask)
{
    if (primask == 0U)
        __enable_irq();
}

void I2CAsyncTransport_Init(I2C_HandleTypeDef *hi2c)
{
    uint32_t primask = lock_interrupts();

    transport_i2c = hi2c;
    transport_result = I2C_ASYNC_IDLE;
    transfer_started_ms = 0U;
    transfer_device_address = 0U;
    error_count = 0U;
    timeout_count = 0U;
    recovery_count = 0U;

    restore_interrupts(primask);
}

uint8_t I2CAsyncTransport_Submit(uint16_t address_7bit,
                                 const uint8_t *data,
                                 uint16_t length)
{
    HAL_StatusTypeDef status;
    uint32_t primask;

    if ((transport_i2c == NULL) || (data == NULL) ||
        (length == 0U) || (length > I2C_ASYNC_MAX_TRANSFER) ||
        (address_7bit == 0U) || (address_7bit > 0x7FU))
        return 0U;

    primask = lock_interrupts();
    if (transport_result != I2C_ASYNC_IDLE)
    {
        restore_interrupts(primask);
        return 0U;
    }

    (void)memcpy(tx_buffer, data, length);
    transfer_device_address = (uint16_t)(address_7bit << 1);
    transfer_started_ms = HAL_GetTick();
    __DMB();
    transport_result = I2C_ASYNC_BUSY;
    restore_interrupts(primask);

    status = HAL_I2C_Master_Transmit_IT(transport_i2c,
                                        transfer_device_address,
                                        tx_buffer,
                                        length);
    if (status != HAL_OK)
    {
        primask = lock_interrupts();
        if (transport_result == I2C_ASYNC_BUSY)
        {
            if (status == HAL_BUSY)
            {
                /*
                 * Another owner or an unfinished HAL operation currently
                 * owns the peripheral. Keep the request pending for retry.
                 */
                transport_result = I2C_ASYNC_IDLE;
            }
            else
            {
                transport_result = I2C_ASYNC_ERROR;
                error_count++;
            }
        }
        restore_interrupts(primask);
        return 0U;
    }

    return 1U;
}

static void recover_peripheral_once(void)
{
    HAL_StatusTypeDef deinit_status;
    HAL_StatusTypeDef init_status;

    if (transport_i2c == NULL)
        return;

    /*
     * Abort is non-blocking in this STM32F4 HAL. Its error callback is ignored
     * while state is RECOVERING. DeInit/Init then restores the peripheral
     * state and re-applies the existing I2C2 pin/clock configuration.
     *
     * This is a peripheral reset, not GPIO clock-pulse recovery. It cannot
     * release a slave physically holding SDA low.
     */
    (void)HAL_I2C_Master_Abort_IT(transport_i2c, transfer_device_address);
    deinit_status = HAL_I2C_DeInit(transport_i2c);
    init_status = (deinit_status == HAL_OK) ?
                  HAL_I2C_Init(transport_i2c) : HAL_ERROR;

    if (init_status == HAL_OK)
        recovery_count++;
}

void I2CAsyncTransport_Service(void)
{
    uint32_t primask;

    if (transport_result != I2C_ASYNC_BUSY)
        return;

    if ((uint32_t)(HAL_GetTick() - transfer_started_ms) <=
        I2C_ASYNC_TIMEOUT_MS)
        return;

    primask = lock_interrupts();
    if (transport_result != I2C_ASYNC_BUSY)
    {
        restore_interrupts(primask);
        return;
    }

    /* Reserve the state before HAL abort can invoke its callback. */
    transport_result = I2C_ASYNC_RECOVERING;
    timeout_count++;
    error_count++;
    restore_interrupts(primask);

    recover_peripheral_once();

    primask = lock_interrupts();
    transport_result = I2C_ASYNC_ERROR;
    restore_interrupts(primask);
}

I2CAsyncResult I2CAsyncTransport_GetResult(void)
{
    return transport_result;
}

void I2CAsyncTransport_AcknowledgeResult(void)
{
    uint32_t primask = lock_interrupts();

    if ((transport_result == I2C_ASYNC_COMPLETE) ||
        (transport_result == I2C_ASYNC_ERROR))
        transport_result = I2C_ASYNC_IDLE;

    restore_interrupts(primask);
}

uint32_t I2CAsyncTransport_ErrorCount(void)
{
    return error_count;
}

uint32_t I2CAsyncTransport_TimeoutCount(void)
{
    return timeout_count;
}

uint32_t I2CAsyncTransport_RecoveryCount(void)
{
    return recovery_count;
}

void I2CAsyncTransport_OnTxComplete(I2C_HandleTypeDef *hi2c)
{
    if ((hi2c == transport_i2c) &&
        (transport_result == I2C_ASYNC_BUSY))
    {
        __DMB();
        transport_result = I2C_ASYNC_COMPLETE;
    }
}

void I2CAsyncTransport_OnError(I2C_HandleTypeDef *hi2c)
{
    if ((hi2c == transport_i2c) &&
        (transport_result == I2C_ASYNC_BUSY))
    {
        error_count++;
        __DMB();
        transport_result = I2C_ASYNC_ERROR;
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
