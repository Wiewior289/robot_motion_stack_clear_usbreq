#include "main.h"
#include "lcd_diagnostic.h"

#include <string.h>

static LcdDiagnosticEvent event_queue[LCD_DIAG_QUEUE_CAPACITY];
static volatile uint32_t queue_head;
static volatile uint32_t queue_tail;
static volatile uint32_t queue_drops;
static volatile uint32_t queue_coalesced;
static LcdDiagnosticSnapshot state_snapshot;

void LCD_DiagnosticInit(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    (void)memset(event_queue, 0, sizeof(event_queue));
    (void)memset(&state_snapshot, 0, sizeof(state_snapshot));
    queue_head = 0U;
    queue_tail = 0U;
    queue_drops = 0U;
    queue_coalesced = 0U;

    if (primask == 0U)
        __enable_irq();
}

uint8_t LCD_DiagnosticPublishEvent(const LcdDiagnosticEvent *event)
{
    uint32_t primask;
    uint32_t head;
    uint32_t next;
    uint32_t tail;

    if (event == NULL)
        return 0U;

    primask = __get_PRIMASK();
    __disable_irq();

    head = queue_head;
    next = (head + 1U) % LCD_DIAG_QUEUE_CAPACITY;
    tail = queue_tail;

    if (next == tail)
    {
        /* Bounded coalescing: replace the newest queued event of the same type. */
        uint32_t index = head;
        uint32_t scanned = 0U;
        uint8_t replaced = 0U;

        while ((scanned < LCD_DIAG_QUEUE_CAPACITY) && (index != tail))
        {
            index = (index == 0U) ? (LCD_DIAG_QUEUE_CAPACITY - 1U) : (index - 1U);
            if (event_queue[index].event_type == event->event_type)
            {
                event_queue[index] = *event;
                queue_coalesced++;
                replaced = 1U;
                break;
            }
            scanned++;
        }
        if (replaced == 0U)
            queue_drops++;

        if (primask == 0U)
            __enable_irq();
        return replaced;
    }

    event_queue[head] = *event;
    __DMB();
    queue_head = next;

    if (primask == 0U)
        __enable_irq();
    return 1U;
}

void LCD_DiagnosticPublishSnapshot(const LcdDiagnosticSnapshot *snapshot)
{
    uint32_t primask;

    if (snapshot == NULL)
        return;

    primask = __get_PRIMASK();
    __disable_irq();
    (void)memcpy(&state_snapshot, snapshot, sizeof(state_snapshot));
    __DMB();
    if (primask == 0U)
        __enable_irq();
}

void LCD_DiagnosticReadSnapshot(LcdDiagnosticSnapshot *snapshot)
{
    uint32_t primask;

    if (snapshot == NULL)
        return;

    primask = __get_PRIMASK();
    __disable_irq();
    (void)memcpy(snapshot, &state_snapshot, sizeof(*snapshot));
    if (primask == 0U)
        __enable_irq();
}

uint8_t LCD_DiagnosticPopEvent(LcdDiagnosticEvent *event)
{
    uint32_t primask;
    uint32_t tail;
    uint32_t head;

    if (event == NULL)
        return 0U;

    primask = __get_PRIMASK();
    __disable_irq();
    tail = queue_tail;
    head = queue_head;

    if (tail == head)
    {
        if (primask == 0U)
            __enable_irq();
        return 0U;
    }

    *event = event_queue[tail];
    __DMB();
    queue_tail = (tail + 1U) % LCD_DIAG_QUEUE_CAPACITY;

    if (primask == 0U)
        __enable_irq();
    return 1U;
}

uint32_t LCD_DiagnosticQueueDrops(void)
{
    return queue_drops;
}

uint32_t LCD_DiagnosticQueueCoalesced(void)
{
    return queue_coalesced;
}
