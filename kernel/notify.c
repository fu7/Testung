#include "notify.h"
#include "string.h"
#include "timer.h"
#include "io.h"

static notification_t items[NOTIFY_MAX];
static int count;

void notify(const char *title, const char *text)
{
    u32 f = irq_save();
    if (count == NOTIFY_MAX) {
        memmove(&items[0], &items[1], (NOTIFY_MAX - 1) * sizeof(items[0]));
        count--;
    }
    notification_t *n = &items[count++];
    memset(n, 0, sizeof(*n));
    strncpy(n->title, title, sizeof(n->title) - 1);
    strncpy(n->text, text, sizeof(n->text) - 1);
    n->tick = timer_ticks();
    irq_restore(f);
}

int notify_count(void) { return count; }

const notification_t *notify_get(int i)
{
    if (i < 0 || i >= count)
        return NULL;
    return &items[count - 1 - i];
}

void notify_clear(void) { count = 0; }

u32 notify_last_tick(void)
{
    return count ? items[count - 1].tick : 0;
}
