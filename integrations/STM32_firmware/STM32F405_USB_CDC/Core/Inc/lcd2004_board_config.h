#ifndef LCD2004_BOARD_CONFIG_H
#define LCD2004_BOARD_CONFIG_H

#include <stdint.h>

/*
 * The PCF8574T address is verified from the board's A0/A1/A2 strap state.
 * The P0..P7 signal mapping and backlight polarity are intentionally NOT
 * assumed. Set this switch to 1 only after measuring the actual adapter.
 */
#ifndef LCD2004_PCF8574_MAPPING_VERIFIED
#define LCD2004_PCF8574_MAPPING_VERIFIED 0U
#endif

#if (LCD2004_PCF8574_MAPPING_VERIFIED > 1U)
#error "LCD2004_PCF8574_MAPPING_VERIFIED must be 0 or 1"
#endif

#if (LCD2004_PCF8574_MAPPING_VERIFIED == 1U)
#ifndef LCD2004_PCF8574_RS_MASK
#error "Define measured LCD2004_PCF8574_RS_MASK"
#endif
#ifndef LCD2004_PCF8574_RW_MASK
#error "Define measured LCD2004_PCF8574_RW_MASK"
#endif
#ifndef LCD2004_PCF8574_EN_MASK
#error "Define measured LCD2004_PCF8574_EN_MASK"
#endif
#ifndef LCD2004_PCF8574_BACKLIGHT_MASK
#error "Define measured LCD2004_PCF8574_BACKLIGHT_MASK"
#endif
#ifndef LCD2004_PCF8574_D4_MASK
#error "Define measured LCD2004_PCF8574_D4_MASK"
#endif
#ifndef LCD2004_PCF8574_D5_MASK
#error "Define measured LCD2004_PCF8574_D5_MASK"
#endif
#ifndef LCD2004_PCF8574_D6_MASK
#error "Define measured LCD2004_PCF8574_D6_MASK"
#endif
#ifndef LCD2004_PCF8574_D7_MASK
#error "Define measured LCD2004_PCF8574_D7_MASK"
#endif
#ifndef LCD2004_PCF8574_BACKLIGHT_ON_LEVEL
#error "Define measured LCD2004_PCF8574_BACKLIGHT_ON_LEVEL"
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 1 when the hardware mapping is verified and the driver is enabled. */
uint8_t LCD2004_BoardInit(void);

#ifdef __cplusplus
}
#endif

#endif
