#include "main.h"
#include "lcd_diagnostic.h"

#include <string.h>

static LcdDiagnosticEvent event_queue[LCD_DIAG_QUEUE_CAPACITY];
static volatile uint8_t queue_head;
static volatile uint8_t queue_tail;
static volatile uint8_t queue_count;
static volatile uint32_t queue_drops;
static volatile uint32_t queue_coalesced;
static LcdDiagnosticSnapshot state_snapshot;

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

void LCD_DiagnosticInit(void)
{
    uint32_t primask = lock_interrupts();

    (void)memset(event_queue, 0, sizeof(event_queue));
    (void)memset(&state_snapshot, 0, sizeof(state_snapshot));
    queue_head = 0U;
    queue_tail = 0U;
    queue_count = 0U;
    queue_drops = 0U;
    queue_coalesced = 0U;

    restore_interrupts(primask);
}

uint8_t LCD_DiagnosticPublishEvent(const LcdDiagnosticEvent *event)
{
    uint32_t primask;
    uint8_t scanned;
    uint8_t index;

    if (event == NULL)
        return 0U;

    primask = lock_interrupts();

    if (queue_count >= LCD_DIAG_QUEUE_CAPACITY)
    {
        /*
         * Bounded coalescing: replace the newest queued event with the same
         * type. The producer never waits for the LCD or for free queue space.
         */
        index = (queue_head == 0U) ?
                (LCD_DIAG_QUEUE_CAPACITY - 1U) : (uint8_t)(queue_head - 1U);

        for (scanned = 0U; scanned < queue_count; scanned++)
        {
            if (event_queue[index].event_type == event->event_type)
            {
                event_queue[index] = *event;
                queue_coalesced++;
                restore_interrupts(primask);
                return 1U;
            }

            index = (index == 0U) ?
                    (LCD_DIAG_QUEUE_CAPACITY - 1U) : (uint8_t)(index - 1U);
        }

        queue_drops++;
        restore_interrupts(primask);
        return 0U;
    }

    event_queue[queue_head] = *event;
    __DMB();
    queue_head++;
    if (queue_head >= LCD_DIAG_QUEUE_CAPACITY)
        queue_head = 0U;
    queue_count++;

    restore_interrupts(primask);
    return 1U;
}

void LCD_DiagnosticPublishSnapshot(const LcdDiagnosticSnapshot *snapshot)
{
    uint32_t primask;

    if (snapshot == NULL)
        return;

    primask = lock_interrupts();
    (void)memcpy(&state_snapshot, snapshot, sizeof(state_snapshot));
    __DMB();
    restore_interrupts(primask);
}

void LCD_DiagnosticReadSnapshot(LcdDiagnosticSnapshot *snapshot)
{
    uint32_t primask;

    if (snapshot == NULL)
        return;

    primask = lock_interrupts();
    (void)memcpy(snapshot, &state_snapshot, sizeof(*snapshot));
    restore_interrupts(primask);
}

uint8_t LCD_DiagnosticPopEvent(LcdDiagnosticEvent *event)
{
    uint32_t primask;

    if (event == NULL)
        return 0U;

    primask = lock_interrupts();
    if (queue_count == 0U)
    {
        restore_interrupts(primask);
        return 0U;
    }

    *event = event_queue[queue_tail];
    __DMB();
    queue_tail++;
    if (queue_tail >= LCD_DIAG_QUEUE_CAPACITY)
        queue_tail = 0U;
    queue_count--;

    restore_interrupts(primask);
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
