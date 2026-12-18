#include "lcd_renderer.h"
#include "lcd_diagnostic.h"
#include "lcd2004_driver.h"
#include "robot_motion_result_v2.h"

#include <stdio.h>
#include <string.h>

#define LCD_RENDER_PERIOD_MS 200U
#define LCD_EVENT_HOLD_MS    1000U

static uint32_t last_render_ms;
static uint32_t render_count;
static uint32_t visible_event_until_ms;
static char frame[LCD2004_ROWS][LCD2004_COLS];
static LcdDiagnosticEvent visible_event;
static LcdDiagnosticEvent deferred_event;
static uint8_t visible_event_valid;
static uint8_t deferred_event_valid;

static void set_line(uint8_t row, const char *text)
{
    size_t length;

    if (row >= LCD2004_ROWS)
        return;

    (void)memset(frame[row], ' ', LCD2004_COLS);
    if (text == NULL)
        return;

    length = strlen(text);
    if (length > LCD2004_COLS)
        length = LCD2004_COLS;
    (void)memcpy(frame[row], text, length);
}

static uint8_t event_priority(uint16_t event_type)
{
    if (event_type == LCD_DIAG_EVENT_FAULT)
        return 0U;
    if ((event_type == LCD_DIAG_EVENT_LATCH) ||
        (event_type == LCD_DIAG_EVENT_TRIGGER) ||
        (event_type == LCD_DIAG_EVENT_REARM))
        return 1U;
    if ((event_type == LCD_DIAG_EVENT_BENCH_CONTROL_ACCEPTED) ||
        (event_type == LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED))
        return 2U;
    if ((event_type == LCD_DIAG_EVENT_COMMAND_ACCEPTED) ||
        (event_type == LCD_DIAG_EVENT_COMMAND_REJECTED))
        return 3U;
    if ((event_type == LCD_DIAG_EVENT_LINK_CONNECTED) ||
        (event_type == LCD_DIAG_EVENT_LINK_DISCONNECTED))
        return 3U;
    return 4U;
}

static uint8_t deadline_reached(uint32_t now_ms, uint32_t deadline_ms)
{
    return ((int32_t)(now_ms - deadline_ms) >= 0) ? 1U : 0U;
}

static void activate_event(const LcdDiagnosticEvent *event, uint32_t now_ms)
{
    visible_event = *event;
    visible_event_valid = 1U;
    visible_event_until_ms = now_ms + LCD_EVENT_HOLD_MS;
}

static void defer_event(const LcdDiagnosticEvent *event)
{
    if ((deferred_event_valid == 0U) ||
        (event_priority(event->event_type) <=
         event_priority(deferred_event.event_type)))
    {
        deferred_event = *event;
        deferred_event_valid = 1U;
    }
}

static void collect_one_event(uint32_t now_ms)
{
    LcdDiagnosticEvent incoming;
    uint8_t visible_expired;

    visible_expired = (visible_event_valid == 0U) ?
                      1U : deadline_reached(now_ms, visible_event_until_ms);

    if (visible_expired != 0U)
    {
        visible_event_valid = 0U;
        if (deferred_event_valid != 0U)
        {
            activate_event(&deferred_event, now_ms);
            deferred_event_valid = 0U;
        }
    }

    /* At most one queue item is consumed per 5 Hz rendering cycle. */
    if (LCD_DiagnosticPopEvent(&incoming) == 0U)
        return;

    if ((visible_event_valid == 0U) ||
        (event_priority(incoming.event_type) <
         event_priority(visible_event.event_type)))
    {
        if (visible_event_valid != 0U)
            defer_event(&visible_event);
        activate_event(&incoming, now_ms);
    }
    else
    {
        defer_event(&incoming);
    }
}

static void render_event(const LcdDiagnosticEvent *event)
{
    char text[LCD2004_COLS + 1U];

    switch (event->event_type)
    {
        case LCD_DIAG_EVENT_LATCH:
            set_line(0U, "DETECTOR: LATCHED");
            break;
        case LCD_DIAG_EVENT_TRIGGER:
            set_line(0U, "DETECTOR: TRIGGER");
            break;
        case LCD_DIAG_EVENT_REARM:
            set_line(0U, "DETECTOR: REARMED");
            break;
        case LCD_DIAG_EVENT_COMMAND_ACCEPTED:
            set_line(0U, "COMMAND: ACCEPTED");
            break;
        case LCD_DIAG_EVENT_COMMAND_REJECTED:
            set_line(0U, "COMMAND: REJECTED");
            break;
        case LCD_DIAG_EVENT_LINK_CONNECTED:
            set_line(0U, "USB: CONNECTED");
            break;
        case LCD_DIAG_EVENT_LINK_DISCONNECTED:
            set_line(0U, "USB: DISCONNECTED");
            break;
        case LCD_DIAG_EVENT_FAULT:
            set_line(0U, "!!! SYSTEM FAULT !!!");
            break;
        case LCD_DIAG_EVENT_BENCH_CONTROL_ACCEPTED:
            set_line(0U, (event->source == 1U) ?
                     "BENCH ARM: ACCEPTED" : "BENCH DISARM: ACCEPT");
            break;
        case LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED:
            set_line(0U, (event->source == 1U) ?
                     "BENCH ARM: REJECTED" : "BENCH DISARM: REJECT");
            break;
        default:
            set_line(0U, "DIAGNOSTIC EVENT");
            break;
    }

    if ((event->event_type == LCD_DIAG_EVENT_LATCH) ||
        (event->event_type == LCD_DIAG_EVENT_TRIGGER) ||
        (event->event_type == LCD_DIAG_EVENT_REARM))
    {
        (void)snprintf(text, sizeof(text), "SENSOR:%u",
                       (unsigned)event->source);
        set_line(1U, text);
        (void)snprintf(text, sizeof(text), "SAMPLE:%lu",
                       (unsigned long)event->argument0);
        set_line(2U, text);
        if (event->event_type == LCD_DIAG_EVENT_LATCH)
            (void)snprintf(text, sizeof(text), "TYPE:%lu",
                           (unsigned long)event->argument1);
        else if (event->event_type == LCD_DIAG_EVENT_TRIGGER)
            (void)snprintf(text, sizeof(text), "MASK:%lu",
                           (unsigned long)event->argument1);
        else
            (void)snprintf(text, sizeof(text), "REARM:%lu",
                           (unsigned long)event->argument1);
        set_line(3U, text);
    }
    else if ((event->event_type == LCD_DIAG_EVENT_COMMAND_ACCEPTED) ||
             (event->event_type == LCD_DIAG_EVENT_COMMAND_REJECTED))
    {
        (void)snprintf(text, sizeof(text), "CMD ID:%lu",
                       (unsigned long)event->argument0);
        set_line(1U, text);
        (void)snprintf(text, sizeof(text), "RESULT:%lu",
                       (unsigned long)event->argument1);
        set_line(2U, text);
        (void)snprintf(text, sizeof(text), "EVENT:%lu",
                       (unsigned long)event->event_id);
        set_line(3U, text);
    }
    else if ((event->event_type == LCD_DIAG_EVENT_BENCH_CONTROL_ACCEPTED) ||
             (event->event_type == LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED))
    {
        (void)snprintf(text, sizeof(text), "REQ:%lu ST:%u A:%u",
                       (unsigned long)event->argument0,
                       (unsigned)((event->argument1 >> 8) & 0x07U),
                       (unsigned)((event->argument1 >> 11) & 0x01U));
        set_line(1U, text);
        (void)snprintf(text, sizeof(text), "REASON:0x%02lX",
                       (unsigned long)(event->argument1 & 0xFFU));
        set_line(2U, text);
        (void)snprintf(text, sizeof(text), "FAULT:0x%08lX",
                       (unsigned long)event->argument2);
        set_line(3U, text);
    }
    else
    {
        (void)snprintf(text, sizeof(text), "EVENT:%lu",
                       (unsigned long)event->event_id);
        set_line(1U, text);
        (void)snprintf(text, sizeof(text), "TIME:%lu",
                       (unsigned long)event->timestamp_us);
        set_line(2U, text);
        set_line(3U, "DIAGNOSTIC ONLY");
    }
}

static void render_snapshot(const LcdDiagnosticSnapshot *snapshot)
{
    set_line(0U, "ROBOT MOTION SYSTEM");

    if ((snapshot->valid_flags & LCD_DIAG_VALID_MOTION_STATE) == 0U)
    {
        set_line(1U, "MOTION: UNKNOWN");
    }
    else
    {
        switch (snapshot->motion_state)
        {
            case 0U: set_line(1U, "MOTION: STANDBY"); break;
            case 1U: set_line(1U, "MOTION: READY"); break;
            case 2U: set_line(1U, "MOTION: MOVING"); break;
            case 3U: set_line(1U, "MOTION: STOPPING"); break;
            case 4U: set_line(1U, "MOTION: STOPPED"); break;
            case 5U: set_line(1U, "MOTION: FAULT"); break;
            default: set_line(1U, "MOTION: INVALID"); break;
        }
    }

    if ((snapshot->valid_flags & LCD_DIAG_VALID_DETECTOR_STATE) == 0U)
    {
        set_line(2U, "DET: NOT CONFIGURED");
    }
    else if ((snapshot->detector_state &
              ROBOT_MOTION_DIAG_STATE_LATCHED) != 0U)
    {
        set_line(2U, "DET: LATCHED");
    }
    else if ((snapshot->detector_state &
              ROBOT_MOTION_DIAG_STATE_TILT_ACTIVE) != 0U)
    {
        set_line(2U, "DET: TILT ACTIVE");
    }
    else if ((snapshot->detector_state &
              ROBOT_MOTION_DIAG_STATE_BASELINE_READY) != 0U)
    {
        set_line(2U, "DET: BASELINE OK");
    }
    else if ((snapshot->detector_state &
              ROBOT_MOTION_DIAG_STATE_ACCEL_VALID) != 0U)
    {
        set_line(2U, "DET: WAIT BASELINE");
    }
    else
    {
        set_line(2U, "DET: WAIT DATA");
    }

    if ((snapshot->valid_flags & LCD_DIAG_VALID_ACTIVE_FAULTS) != 0U)
    {
        char fault_text[LCD2004_COLS + 1U];
        (void)snprintf(fault_text, sizeof(fault_text), "FAULTS:0x%08lX",
                       (unsigned long)snapshot->active_fault_flags);
        set_line(3U, fault_text);
    }
    else if ((snapshot->valid_flags & LCD_DIAG_VALID_LINK_STATE) == 0U)
        set_line(3U, "USB: UNKNOWN");
    else
        set_line(3U, snapshot->link_state ? "USB: CONNECTED" :
                                           "USB: DISCONNECTED");
}

void LCDRenderer_Init(void)
{
    uint8_t row;

    for (row = 0U; row < LCD2004_ROWS; row++)
        (void)memset(frame[row], ' ', LCD2004_COLS);

    (void)memset(&visible_event, 0, sizeof(visible_event));
    (void)memset(&deferred_event, 0, sizeof(deferred_event));
    last_render_ms = 0U;
    render_count = 0U;
    visible_event_until_ms = 0U;
    visible_event_valid = 0U;
    deferred_event_valid = 0U;
}

void LCDRenderer_Service(uint32_t now_ms)
{
    LcdDiagnosticSnapshot snapshot;
    uint8_t row;

    if ((uint32_t)(now_ms - last_render_ms) < LCD_RENDER_PERIOD_MS)
        return;
    last_render_ms = now_ms;
    render_count++;

    collect_one_event(now_ms);
    if (visible_event_valid != 0U)
    {
        render_event(&visible_event);
    }
    else
    {
        LCD_DiagnosticReadSnapshot(&snapshot);
        render_snapshot(&snapshot);
    }

    for (row = 0U; row < LCD2004_ROWS; row++)
        (void)LCD2004_WriteLine(row, frame[row]);
}

uint32_t LCDRenderer_GetRenderCount(void)
{
    return render_count;
}
