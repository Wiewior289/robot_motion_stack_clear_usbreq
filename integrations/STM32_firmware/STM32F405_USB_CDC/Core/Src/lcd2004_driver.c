#include "main.h"
#include "lcd2004_driver.h"
#include "i2c_async_transport.h"

#include <string.h>

#define LCD_POWERUP_DELAY_MS  50U
#define LCD_BOOT_NIBBLE_DELAY_MS 5U
#define LCD_COMMAND_DELAY_MS  1U
#define LCD_CLEAR_DELAY_MS    2U
#define LCD_RETRY_DELAY_MS    1U

typedef enum
{
    LCD_TX_ACTION_NONE = 0U,
    LCD_TX_ACTION_BOOT_NIBBLE,
    LCD_TX_ACTION_INIT_COMMAND,
    LCD_TX_ACTION_CELL
} LcdTxAction;

static LCD2004Config lcd_config;
static LCD2004State lcd_state;
static LcdTxAction tx_action;
static uint8_t tx_pending;
static uint8_t inflight_row;
static uint8_t inflight_col;
static uint8_t inflight_char;
static uint8_t boot_step;
static uint8_t init_command_step;
static uint32_t ready_at_ms;
static uint32_t retry_at_ms;
static uint32_t lcd_errors;
static uint32_t lcd_tx_count;
static uint32_t lcd_init_count;
static uint32_t lcd_last_success_ms;

static uint8_t desired[LCD2004_ROWS][LCD2004_COLS];
static uint8_t committed[LCD2004_ROWS][LCD2004_COLS];

static const uint8_t init_commands[] = {0x28U, 0x0CU, 0x06U, 0x01U};
static const uint8_t ddram_row_base[LCD2004_ROWS] = {0x00U, 0x40U, 0x14U, 0x54U};

static uint8_t config_valid(const LCD2004Config *cfg)
{
    uint8_t used = 0U;
    uint8_t i;
    const uint8_t masks[] = {
        cfg->rs_mask, cfg->rw_mask, cfg->en_mask, cfg->backlight_mask,
        cfg->data_mask[0], cfg->data_mask[1],
        cfg->data_mask[2], cfg->data_mask[3]
    };

    if ((cfg->address_7bit > 0x7FU) || (cfg->address_7bit == 0U))
        return 0U;

    for (i = 0U; i < (uint8_t)(sizeof(masks) / sizeof(masks[0])); i++)
    {
        if ((masks[i] == 0U) || ((masks[i] & (uint8_t)(masks[i] - 1U)) != 0U) ||
            ((used & masks[i]) != 0U))
            return 0U;
        used |= masks[i];
    }
    return (cfg->backlight_on_level <= 1U) ? 1U : 0U;
}

static uint8_t expander_state(uint8_t nibble, uint8_t rs, uint8_t enable)
{
    uint8_t value = 0U;
    uint8_t i;

    if (rs != 0U) value |= lcd_config.rs_mask;
    /* RW is always held low: this driver is write-only. */
    if ((enable != 0U)) value |= lcd_config.en_mask;

    if (lcd_config.backlight_on_level != 0U)
        value |= lcd_config.backlight_mask;

    for (i = 0U; i < 4U; i++)
    {
        if ((nibble & (uint8_t)(1U << i)) != 0U)
            value |= lcd_config.data_mask[i];
    }
    return value;
}

static void encode_nibble(uint8_t nibble,
                          uint8_t rs,
                          uint8_t *out,
                          uint8_t *offset)
{
    uint8_t base = expander_state(nibble, rs, 0U);
    out[(*offset)++] = base;
    out[(*offset)++] = (uint8_t)(base | lcd_config.en_mask);
    out[(*offset)++] = base;
}

static void encode_lcd_byte(uint8_t value,
                            uint8_t rs,
                            uint8_t *out,
                            uint8_t *offset)
{
    encode_nibble((uint8_t)(value >> 4), rs, out, offset);
    encode_nibble((uint8_t)(value & 0x0FU), rs, out, offset);
}

static uint8_t submit_buffer(const uint8_t *data, uint16_t length,
                             LcdTxAction action)
{
    if (I2CAsyncTransport_Submit(lcd_config.address_7bit, data, length) == 0U)
    {
        /* HAL_BUSY is normal; avoid hammering the peripheral every loop pass. */
        retry_at_ms = HAL_GetTick() + LCD_RETRY_DELAY_MS;
        return 0U;
    }
    tx_action = action;
    tx_pending = 1U;
    lcd_tx_count++;
    return 1U;
}

static uint8_t submit_boot_nibble(uint8_t nibble)
{
    uint8_t bytes[3];
    uint8_t offset = 0U;

    encode_nibble(nibble, 0U, bytes, &offset);
    return submit_buffer(bytes, offset, LCD_TX_ACTION_BOOT_NIBBLE);
}

static uint8_t submit_init_command(uint8_t command)
{
    uint8_t bytes[6];
    uint8_t offset = 0U;

    encode_lcd_byte(command, 0U, bytes, &offset);
    return submit_buffer(bytes, offset, LCD_TX_ACTION_INIT_COMMAND);
}

static uint8_t find_dirty_cell(uint8_t *row, uint8_t *col)
{
    uint8_t r;
    uint8_t c;

    for (r = 0U; r < LCD2004_ROWS; r++)
    {
        for (c = 0U; c < LCD2004_COLS; c++)
        {
            if (desired[r][c] != committed[r][c])
            {
                *row = r;
                *col = c;
                return 1U;
            }
        }
    }
    return 0U;
}

static uint8_t submit_cell(uint8_t row, uint8_t col)
{
    uint8_t bytes[12];
    uint8_t offset = 0U;
    uint8_t address = (uint8_t)(0x80U | (ddram_row_base[row] + col));
    uint8_t value = desired[row][col];

    encode_lcd_byte(address, 0U, bytes, &offset);
    encode_lcd_byte(value, 1U, bytes, &offset);

    if (submit_buffer(bytes, offset, LCD_TX_ACTION_CELL) == 0U)
        return 0U;

    inflight_row = row;
    inflight_col = col;
    inflight_char = value;
    return 1U;
}

uint8_t LCD2004_Init(const LCD2004Config *config)
{
    if ((config == NULL) || (config_valid(config) == 0U))
    {
        lcd_state = LCD2004_STATE_DISABLED;
        return 0U;
    }

    lcd_config = *config;
    (void)memset(desired, ' ', sizeof(desired));
    /*
     * The final LCD clear command empties DDRAM. Start the software shadow
     * from the same blank state so boot does not issue 80 redundant writes.
     */
    (void)memset(committed, ' ', sizeof(committed));

    tx_action = LCD_TX_ACTION_NONE;
    tx_pending = 0U;
    boot_step = 0U;
    init_command_step = 0U;
    ready_at_ms = HAL_GetTick() + LCD_POWERUP_DELAY_MS;
    retry_at_ms = HAL_GetTick();
    lcd_init_count++;
    lcd_state = LCD2004_STATE_INITIALIZING;
    return 1U;
}

uint8_t LCD2004_WriteLine(uint8_t row, const char line[LCD2004_COLS])
{
    if ((lcd_state == LCD2004_STATE_DISABLED) ||
        (lcd_state == LCD2004_STATE_FAULT) ||
        (row >= LCD2004_ROWS) || (line == NULL))
        return 0U;

    (void)memcpy(desired[row], line, LCD2004_COLS);
    return 1U;
}

void LCD2004_Service(void)
{
    I2CAsyncResult result;
    uint8_t row;
    uint8_t col;

    if ((lcd_state == LCD2004_STATE_DISABLED) ||
        (lcd_state == LCD2004_STATE_FAULT))
        return;

    result = I2CAsyncTransport_GetResult();

    /*
     * Submit() may fail synchronously before tx_pending is armed (for example
     * HAL_ERROR). Catch that terminal result here instead of retrying forever.
     */
    if ((tx_pending == 0U) && (result == I2C_ASYNC_ERROR))
    {
        lcd_errors++;
        lcd_state = LCD2004_STATE_FAULT;
        return;
    }

    if (tx_pending != 0U)
    {
        if ((result == I2C_ASYNC_BUSY) ||
            (result == I2C_ASYNC_WAIT_BUS_IDLE) ||
            (result == I2C_ASYNC_RECOVERING))
            return;

        if (result != I2C_ASYNC_COMPLETE)
        {
            lcd_errors++;
            lcd_state = LCD2004_STATE_FAULT;
            return;
        }

        I2CAsyncTransport_AcknowledgeResult();
        tx_pending = 0U;
        lcd_last_success_ms = HAL_GetTick();

        if (tx_action == LCD_TX_ACTION_BOOT_NIBBLE)
        {
            boot_step++;
            ready_at_ms = HAL_GetTick() +
                ((boot_step == 1U) ? LCD_BOOT_NIBBLE_DELAY_MS : 1U);
        }
        else if (tx_action == LCD_TX_ACTION_INIT_COMMAND)
        {
            uint8_t completed = init_command_step;
            init_command_step++;
            ready_at_ms = HAL_GetTick() +
                ((completed == 3U) ? LCD_CLEAR_DELAY_MS : LCD_COMMAND_DELAY_MS);
            if (init_command_step >= (uint8_t)(sizeof(init_commands) /
                                                 sizeof(init_commands[0])))
                lcd_state = LCD2004_STATE_READY;
        }
        else if (tx_action == LCD_TX_ACTION_CELL)
        {
            committed[inflight_row][inflight_col] = inflight_char;
        }
        tx_action = LCD_TX_ACTION_NONE;
    }

    /* Signed subtraction keeps both deadlines correct across HAL tick wrap. */
    if ((int32_t)(HAL_GetTick() - ready_at_ms) < 0)
        return;
    if ((int32_t)(HAL_GetTick() - retry_at_ms) < 0)
        return;

    if (lcd_state == LCD2004_STATE_INITIALIZING)
    {
        if (boot_step < 3U)
        {
            (void)submit_boot_nibble(0x03U);
            return;
        }
        if (boot_step == 3U)
        {
            (void)submit_boot_nibble(0x02U);
            return;
        }
        if (init_command_step <
            (uint8_t)(sizeof(init_commands) / sizeof(init_commands[0])))
        {
            (void)submit_init_command(init_commands[init_command_step]);
            return;
        }
        return;
    }

    if (lcd_state == LCD2004_STATE_READY)
    {
        if (find_dirty_cell(&row, &col) != 0U)
        {
            if (submit_cell(row, col) == 0U)
            {
                /* Transport busy is normal; retry on the next service call. */
                if (I2CAsyncTransport_GetResult() == I2C_ASYNC_ERROR)
                {
                    lcd_errors++;
                    lcd_state = LCD2004_STATE_FAULT;
                }
            }
        }
    }
}

LCD2004State LCD2004_GetState(void)
{
    return lcd_state;
}

uint32_t LCD2004_GetErrorCount(void)
{
    return lcd_errors;
}

uint32_t LCD2004_GetTxCount(void)
{
    return lcd_tx_count;
}

uint32_t LCD2004_GetInitCount(void)
{
    return lcd_init_count;
}

uint32_t LCD2004_GetLastSuccessMs(void)
{
    return lcd_last_success_ms;
}
