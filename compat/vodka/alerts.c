#include "host.h"
#include "internal.h"
#include <string.h>

enum { PAGES = 8 };
typedef struct {
    int id, count, pressed;
    bool open;
    VwAlert text;
} Page;
static Page pages[PAGES];

void vw_alerts_reset(void)
{
    memset(pages, 0, sizeof pages);
}

static Page *find(int id)
{
    if (!vw_participant() || id <= 0) return NULL;
    for (unsigned i = 0; i < PAGES; ++i) if (pages[i].id == id) return &pages[i];
    return NULL;
}

static int buttons(char *dst, const char *src)
{
    if (!*src) src = "Back";
    if (!vw_text(src, 260, false)) return 0;
    int count = 0;
    while (*src) {
        const char *end = strchr(src, '\n');
        size_t len = end ? (size_t)(end - src) : strlen(src);
        if (len && src[len - 1] == '\r') --len;
        if (!len || len > 63 || count == 4) return 0;
        if (count++) *dst++ = '\n';
        memcpy(dst, src, len);
        dst[len] = 0;
        if (!vw_text(dst, 63, true)) return 0;
        dst += len;
        if (!end) break;
        src = end + 1;
    }
    return count;
}

/* Validate into a private copy. A bad update cannot lose an unread pick. */
static bool show(Page *page, const char *heading, const char *body, const char *labels)
{
    if (!vw_text(body, 4095, false) || !*body) return false;
    Page next = *page;
    if (heading) {
        if (!vw_text(heading, 127, true) || !*heading) return false;
        strcpy(next.text.heading, heading);
    }
    if (labels) {
        next.count = buttons(next.text.buttons, labels);
        if (!next.count) return false;
    }
    strcpy(next.text.body, body);
    for (char *p = next.text.body; *p; ++p) if (*p == '\n') *p = ' ';
    if (!vw_text(next.text.body, 4095, true)) return false;
    strcpy(next.text.body, body);
    next.open = true;
    *page = next;
    return true;
}

int alertOpen(const char *heading, const char *body, const char *labels)
{
    if (!vw_participant() || !heading) return 0;
    Page *slot = NULL;
    for (unsigned i = 0; i < PAGES; ++i) {
        Page *p = &pages[i];
        if (!p->id) { slot = p; break; }
        if (!p->open && !p->pressed && (!slot || p->id < slot->id)) slot = p;
    }
    Page p = {0};
    if (!slot || !show(&p, heading, body, labels ? labels : "")) return 0;
    p.id = vw_next_id();
    if (p.id) *slot = p;
    return p.id;
}

BOOL alertUpdate(int id, const char *heading, const char *body, const char *labels)
{
    Page *p = find(id);
    return p && show(p, heading, body, labels);
}

int alertState(int id)
{
    Page *p = find(id);
    return p ? (p->open ? 1 : 0) | (p->pressed ? 2 : 0) : -1;
}

int alertPoll(int id)
{
    Page *p = find(id);
    if (!p) return -1;
    int button = p->pressed;
    p->pressed = 0;
    return button;
}

BOOL alertClose(int id)
{
    Page *p = find(id);
    if (!p) return FALSE;
    *p = (Page){0};
    return TRUE;
}

bool vw_alert_press(int id, int button)
{
    Page *p = vw_idle_driver() ? find(id) : NULL;
    if (!p || !p->open || button < 1 || button > p->count) return false;
    p->open = false;
    p->pressed = button;
    return true;
}

bool vw_alert_read(int id, VwAlert *out)
{
    Page *p = vw_idle_driver() ? find(id) : NULL;
    if (!p || !p->open || !out) return false;
    *out = p->text;
    return true;
}
