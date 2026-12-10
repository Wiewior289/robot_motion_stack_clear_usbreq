#ifndef LCD2004_DRIVER_H
#define LCD2004_DRIVER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LCD2004_COLS 20U
#define LCD2004_ROWS 4U
#define LCD2004_DEFAULT_ADDRESS 0x27U

typedef struct
{
    uint16_t address_7bit;
    uint8_t rs_mask;
    uint8_t rw_mask;
    uint8_t en_mask;
    uint8_t backlight_mask;
    uint8_t data_mask[4]; /* D4, D5, D6, D7 */
    uint8_t backlight_on_level; /* 1: bit high turns light on, 0: bit low */
} LCD2004Config;

typedef enum
{
    LCD2004_STATE_DISABLED = 0U,
    LCD2004_STATE_INITIALIZING,
    LCD2004_STATE_READY,
    LCD2004_STATE_FAULT
} LCD2004State;

/* Config is mandatory. Do not pass an unverified PCF8574 bit mapping. */
uint8_t LCD2004_Init(const LCD2004Config *config);
void LCD2004_Service(void);
uint8_t LCD2004_WriteLine(uint8_t row, const char line[LCD2004_COLS]);
LCD2004State LCD2004_GetState(void);
uint32_t LCD2004_GetErrorCount(void);
uint32_t LCD2004_GetTxCount(void);
uint32_t LCD2004_GetInitCount(void);
uint32_t LCD2004_GetLastSuccessMs(void);

#ifdef __cplusplus
}
#endif
#endif
