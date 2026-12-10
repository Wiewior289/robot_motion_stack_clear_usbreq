#include "lcd_renderer.h"
#include "lcd_diagnostic.h"
#include "lcd2004_driver.h"

#include <stdio.h>
#include <string.h>

#define LCD_RENDER_PERIOD_MS 200U

static uint32_t last_render_ms;
static char frame[LCD2004_ROWS][LCD2004_COLS];

static void set_line(uint8_t row, const char *text)
{
    size_t length = 0U;

    (void)memset(frame[row], ' ', LCD2004_COLS);
    if (text == NULL)
        return;

    length = strlen(text);
    if (length > LCD2004_COLS)
        length = LCD2004_COLS;
    (void)memcpy(frame[row], text, length);
}

void LCDRenderer_Init(void)
{
    uint8_t row;

    for (row = 0U; row < LCD2004_ROWS; row++)
        (void)memset(frame[row], ' ', LCD2004_COLS);
    last_render_ms = 0U;
}

void LCDRenderer_Service(uint32_t now_ms)
{
    LcdDiagnosticSnapshot snapshot;
    LcdDiagnosticEvent event;
    char text[LCD2004_COLS + 1U];
    uint8_t row;
    uint8_t has_event = 0U;

    if ((uint32_t)(now_ms - last_render_ms) < LCD_RENDER_PERIOD_MS)
        return;
    last_render_ms = now_ms;

    while (LCD_DiagnosticPopEvent(&event) != 0U)
    {
        has_event = 1U;
        set_line(0U, "DIAGNOSTIC EVENT");
        (void)snprintf(text, sizeof(text), "TYPE:%u ID:%lu",
                       (unsigned)event.event_type,
                       (unsigned long)event.event_id);
        set_line(1U, text);
        (void)snprintf(text, sizeof(text), "SRC:%u ARG:%lu",
                       (unsigned)event.source,
                       (unsigned long)event.argument0);
        set_line(2U, text);
        (void)snprintf(text, sizeof(text), "ARG1:%lu",
                       (unsigned long)event.argument1);
        set_line(3U, text);
    }

    LCD_DiagnosticReadSnapshot(&snapshot);

    if (has_event == 0U)
    {
        set_line(0U, "ROBOT MOTION SYSTEM");
        if ((snapshot.valid_flags & LCD_DIAG_VALID_MOTION_STATE) != 0U)
        {
            (void)snprintf(text, sizeof(text), "MOTION STATE:%u",
                           (unsigned)snapshot.motion_state);
            set_line(1U, text);
        }
        else set_line(1U, "MOTION: NOT PUBLISHED");

        if ((snapshot.valid_flags & LCD_DIAG_VALID_DETECTOR_STATE) != 0U)
        {
            (void)snprintf(text, sizeof(text), "DETECTOR FLAGS:%02X",
                           (unsigned)snapshot.detector_state);
            set_line(2U, text);
        }
        else set_line(2U, "DETECTOR: N/A");

        if ((snapshot.valid_flags & LCD_DIAG_VALID_LINK_STATE) != 0U)
            set_line(3U, snapshot.link_state ? "LINK: CONNECTED" : "LINK: LOST");
        else
            set_line(3U, "LINK: NOT PUBLISHED");
    }

    for (row = 0U; row < LCD2004_ROWS; row++)
        (void)LCD2004_WriteLine(row, frame[row]);
}
