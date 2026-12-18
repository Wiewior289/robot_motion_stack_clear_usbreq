#ifndef LCD_DIAGNOSTIC_H
#define LCD_DIAGNOSTIC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LCD_DIAG_QUEUE_CAPACITY 16U

typedef enum
{
    LCD_DIAG_EVENT_NONE = 0U,
    LCD_DIAG_EVENT_LATCH,
    LCD_DIAG_EVENT_TRIGGER,
    LCD_DIAG_EVENT_REARM,
    LCD_DIAG_EVENT_COMMAND_ACCEPTED,
    LCD_DIAG_EVENT_COMMAND_REJECTED,
    LCD_DIAG_EVENT_LINK_CONNECTED,
    LCD_DIAG_EVENT_LINK_DISCONNECTED,
    LCD_DIAG_EVENT_FAULT,
    LCD_DIAG_EVENT_BENCH_CONTROL_ACCEPTED,
    LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED
} LcdDiagnosticEventType;

typedef enum
{
    LCD_DIAG_VALID_MOTION_STATE   = 1U << 0,
    LCD_DIAG_VALID_DETECTOR_STATE = 1U << 1,
    LCD_DIAG_VALID_LINK_STATE     = 1U << 2,
    LCD_DIAG_VALID_ACTIVE_FAULTS  = 1U << 3,
    LCD_DIAG_VALID_COMMAND_ID     = 1U << 4,
    LCD_DIAG_VALID_EVENT          = 1U << 5
} LcdDiagnosticValidFlags;

typedef struct
{
    uint32_t timestamp_us;
    uint32_t event_id;
    uint16_t event_type;
    uint16_t source;
    uint32_t argument0;
    uint32_t argument1;
    uint32_t argument2;
} LcdDiagnosticEvent;

typedef struct
{
    uint32_t timestamp_us;
    uint32_t valid_flags;
    uint32_t active_fault_flags;
    uint32_t active_command_id;
    uint32_t last_event_id;
    uint16_t motion_state;
    uint16_t detector_state;
    uint8_t link_state;
    uint8_t last_event_type;
} LcdDiagnosticSnapshot;

void LCD_DiagnosticInit(void);
uint8_t LCD_DiagnosticPublishEvent(const LcdDiagnosticEvent *event);
void LCD_DiagnosticPublishSnapshot(const LcdDiagnosticSnapshot *snapshot);
void LCD_DiagnosticReadSnapshot(LcdDiagnosticSnapshot *snapshot);
uint8_t LCD_DiagnosticPopEvent(LcdDiagnosticEvent *event);
uint32_t LCD_DiagnosticQueueDrops(void);
uint32_t LCD_DiagnosticQueueCoalesced(void);

#ifdef __cplusplus
}
#endif
#endif
