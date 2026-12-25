#include "main.h"
#include "i2c_async_transport.h"

#include <string.h>

#define I2C_ASYNC_TIMEOUT_MS 30U

typedef enum
{
    I2C_RECOVERY_STEP_ABORT = 0U,
    I2C_RECOVERY_STEP_DEINIT,
    I2C_RECOVERY_STEP_INIT
} I2CRecoveryStep;

static I2C_HandleTypeDef *transport_i2c;
static uint8_t tx_buffer[I2C_ASYNC_MAX_TRANSFER];
static volatile I2CAsyncResult transport_result;
static volatile I2CRecoveryStep recovery_step;
static volatile uint32_t error_count;
static volatile uint32_t timeout_count;
static volatile uint32_t recovery_count;
static uint32_t transfer_started_ms;
static uint32_t bus_busy_started_ms;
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

static uint8_t peripheral_and_bus_are_idle(void)
{
    if (transport_i2c == NULL)
        return 0U;

    return ((HAL_I2C_GetState(transport_i2c) == HAL_I2C_STATE_READY) &&
            (__HAL_I2C_GET_FLAG(transport_i2c, I2C_FLAG_BUSY) == RESET)) ?
           1U : 0U;
}

static void enter_recovery(uint8_t timed_out)
{
    uint32_t primask = lock_interrupts();

    if ((transport_result == I2C_ASYNC_BUSY) ||
        (transport_result == I2C_ASYNC_WAIT_BUS_IDLE))
    {
        transport_result = I2C_ASYNC_RECOVERING;
        recovery_step = I2C_RECOVERY_STEP_ABORT;
        error_count++;
        if (timed_out != 0U)
            timeout_count++;
    }

    restore_interrupts(primask);
}

void I2CAsyncTransport_Init(I2C_HandleTypeDef *hi2c)
{
    uint32_t primask = lock_interrupts();

    transport_i2c = hi2c;
    transport_result = I2C_ASYNC_IDLE;
    recovery_step = I2C_RECOVERY_STEP_ABORT;
    transfer_started_ms = 0U;
    bus_busy_started_ms = 0U;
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
    uint32_t now_ms;

    if ((transport_i2c == NULL) || (data == NULL) ||
        (length == 0U) || (length > I2C_ASYNC_MAX_TRANSFER) ||
        (address_7bit == 0U) || (address_7bit > 0x7FU))
        return 0U;

    now_ms = HAL_GetTick();
    primask = lock_interrupts();
    if (transport_result != I2C_ASYNC_IDLE)
    {
        restore_interrupts(primask);
        return 0U;
    }

    /*
     * Reject a busy peripheral/bus before entering the HAL start routine.
     * The matching HAL IT entry point is also patched to return immediately
     * on BUSY, closing the race between this check and the HAL call.
     */
    if ((HAL_I2C_GetState(transport_i2c) != HAL_I2C_STATE_READY) ||
        (__HAL_I2C_GET_FLAG(transport_i2c, I2C_FLAG_BUSY) != RESET))
    {
        bus_busy_started_ms = now_ms;
        transport_result = I2C_ASYNC_WAIT_BUS_IDLE;
        restore_interrupts(primask);
        return 0U;
    }

    (void)memcpy(tx_buffer, data, length);
    transfer_device_address = (uint16_t)(address_7bit << 1);
    transfer_started_ms = now_ms;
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
                 * Do not collapse persistent BUSY to IDLE. Track its age so
                 * the independent service can recover it after a bounded
                 * timeout while the LCD caller retries at its own cadence.
                 */
                bus_busy_started_ms = HAL_GetTick();
                transport_result = I2C_ASYNC_WAIT_BUS_IDLE;
            }
            else
            {
                error_count++;
                recovery_step = I2C_RECOVERY_STEP_ABORT;
                transport_result = I2C_ASYNC_RECOVERING;
            }
        }
        restore_interrupts(primask);
        return 0U;
    }

    return 1U;
}

void I2CAsyncTransport_Service(void)
{
    I2CAsyncResult state;
    uint32_t now_ms;

    if (transport_i2c == NULL)
        return;

    state = transport_result;
    now_ms = HAL_GetTick();

    if (state == I2C_ASYNC_BUSY)
    {
        if ((uint32_t)(now_ms - transfer_started_ms) > I2C_ASYNC_TIMEOUT_MS)
            enter_recovery(1U);
        return;
    }

    if (state == I2C_ASYNC_WAIT_BUS_IDLE)
    {
        if (peripheral_and_bus_are_idle() != 0U)
        {
            uint32_t primask = lock_interrupts();
            if (transport_result == I2C_ASYNC_WAIT_BUS_IDLE)
                transport_result = I2C_ASYNC_IDLE;
            restore_interrupts(primask);
            return;
        }

        if ((uint32_t)(now_ms - bus_busy_started_ms) > I2C_ASYNC_TIMEOUT_MS)
            enter_recovery(1U);
        return;
    }

    if (state != I2C_ASYNC_RECOVERING)
        return;

    /*
     * Recovery is deliberately split over separate service turns. Each call
     * performs at most one HAL phase and never waits for bus flags or callbacks.
     * This service is invoked by RobotFirmwareApp outside the LCD driver.
     */
    switch (recovery_step)
    {
        case I2C_RECOVERY_STEP_ABORT:
            if ((HAL_I2C_GetState(transport_i2c) == HAL_I2C_STATE_BUSY_TX) ||
                (HAL_I2C_GetState(transport_i2c) == HAL_I2C_STATE_BUSY_RX))
            {
                (void)HAL_I2C_Master_Abort_IT(
                    transport_i2c, transfer_device_address);
            }
            recovery_step = I2C_RECOVERY_STEP_DEINIT;
            break;

        case I2C_RECOVERY_STEP_DEINIT:
            if (HAL_I2C_DeInit(transport_i2c) == HAL_OK)
            {
                recovery_step = I2C_RECOVERY_STEP_INIT;
            }
            else
            {
                transport_result = I2C_ASYNC_ERROR;
            }
            break;

        case I2C_RECOVERY_STEP_INIT:
            if (HAL_I2C_Init(transport_i2c) == HAL_OK)
                recovery_count++;
            else
                error_count++;

            /* Recovery is complete; surface a terminal result to the LCD. */
            transport_result = I2C_ASYNC_ERROR;
            break;

        default:
            error_count++;
            transport_result = I2C_ASYNC_ERROR;
            break;
    }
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
        recovery_step = I2C_RECOVERY_STEP_ABORT;
        __DMB();
        transport_result = I2C_ASYNC_RECOVERING;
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
