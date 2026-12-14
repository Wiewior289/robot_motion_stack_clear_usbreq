#include "lcd2004_board_config.h"
#include "lcd2004_driver.h"

#if (LCD2004_PCF8574_MAPPING_VERIFIED == 1U)
static const LCD2004Config board_lcd_config =
{
    .address_7bit = LCD2004_DEFAULT_ADDRESS,
    .rs_mask = LCD2004_PCF8574_RS_MASK,
    .rw_mask = LCD2004_PCF8574_RW_MASK,
    .en_mask = LCD2004_PCF8574_EN_MASK,
    .backlight_mask = LCD2004_PCF8574_BACKLIGHT_MASK,
    .data_mask =
    {
        LCD2004_PCF8574_D4_MASK,
        LCD2004_PCF8574_D5_MASK,
        LCD2004_PCF8574_D6_MASK,
        LCD2004_PCF8574_D7_MASK
    },
    .backlight_on_level = LCD2004_PCF8574_BACKLIGHT_ON_LEVEL
};
#endif

uint8_t LCD2004_BoardInit(void)
{
#if (LCD2004_PCF8574_MAPPING_VERIFIED == 1U)
    return LCD2004_Init(&board_lcd_config);
#else
    /* Fail closed: no guessed expander mapping is allowed to reach the bus. */
    (void)LCD2004_Init((const LCD2004Config *)0);
    return 0U;
#endif
}
