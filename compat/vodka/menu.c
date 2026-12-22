/* Script-side registry. A menu can inspect copies, not callback pointers. */
#include "host.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

enum { PAGE_LIMIT = 16, ITEM_LIMIT = 64 };
typedef struct {
    int id, count;
    char title[129];
    VhMenuItem items[ITEM_LIMIT];
} Page;

static Page pages[PAGE_LIMIT];
static int count, pending;
static uint32_t version = 1;
static bool calling;

void vw_menu_reset(void)
{
    for (int i = 0; i < count; ++i)
        for (int j = 0; j < pages[i].count; ++j)
            free((void *)pages[i].items[j].label); /* owns both strings */
    if (count) {
        memset(pages, 0, (size_t)count * sizeof *pages);
        ++version;
    }
    pending = count = 0;
}

static Page *find_page(int id)
{
    if (vw_participant())
        for (int i = 0; i < count; ++i) if (pages[i].id == id) return &pages[i];
    return NULL;
}

static VhMenuItem *find_item(int page, int item)
{
    Page *p = find_page(page);
    return p && item >= 0 && item < p->count ? &p->items[item] : NULL;
}

static int clamp(const VhMenuItem *it, int value)
{
    int lo = 0, hi = 0;
    if (it->kind == VH_ITEM_TOGGLE) return value != 0;
    if (it->kind == VH_ITEM_SLIDER) {
        lo = it->min;
        hi = it->max;
    } else if (it->kind == VH_ITEM_CHOICE) {
        for (const char *s = it->options; *s; ++s) hi += *s == '\n';
    }
    return value < lo ? lo : value > hi ? hi : value;
}

int menuPageAdd(HMODULE module, const char *title)
{
    if (!vw_owns(module) || count == PAGE_LIMIT || !vw_text(title, 128, false) || !*title) return 0;
    int id = vw_next_id();
    if (!id) return 0;
    Page *p = &pages[count++];
    p->id = id;
    p->count = 0;
    strcpy(p->title, title);
    ++version;
    return id;
}

int menuItemAdd(int page, const VhMenuItem *item)
{
    Page *p = find_page(page);
    if (!p || p->count == ITEM_LIMIT || !item || item->size < sizeof *item ||
        item->kind < VH_ITEM_ACTION || item->kind > VH_ITEM_INFO ||
        !vw_text(item->label, 256, false) || !*item->label) return -1;
    const char *opts = item->options ? item->options : "";
    if (!vw_text(opts, 4096, false) || (item->kind == VH_ITEM_CHOICE && !*opts) ||
        (item->kind == VH_ITEM_SLIDER && (item->min > item->max || item->step <= 0)) ||
        (item->kind == VH_ITEM_LINK && !find_page(item->link))) return -1;
    size_t n = strlen(item->label) + 1;
    char *text = malloc(n + strlen(opts) + 1);
    if (!text) return -1;
    VhMenuItem *it = &p->items[p->count];
    *it = *item;
    it->size = sizeof *it;
    it->label = strcpy(text, item->label);
    it->options = strcpy(text + n, opts);
    it->value = clamp(it, item->value);
    ++version;
    return p->count++;
}

BOOL menuItemSet(int page, int item, int value)
{
    VhMenuItem *it = find_item(page, item);
    if (!it) return FALSE;
    value = clamp(it, value);
    if (value != it->value) {
        it->value = value;
        ++version;
    }
    return TRUE;
}

BOOL menuPageOpen(int page)
{
    if (!find_page(page)) return FALSE;
    pending = page;
    return TRUE;
}

int menuTakeOpen(void)
{
    if (!vw_participant()) return 0;
    int id = pending;
    pending = 0;
    return id;
}

uint32_t menuRegistryVersion(void)
{
    return vw_participant() ? version : 0;
}

int menuPageList(int *ids, int cap)
{
    if (!vw_participant()) return 0;
    for (int i = 0; ids && i < cap && i < count; ++i) ids[i] = pages[i].id;
    return count;
}

int menuPageInfo(int page, char *title, int cap)
{
    Page *p = find_page(page);
    if (!p) return -1;
    vw_copy_text(title, cap, p->title);
    return p->count;
}

int menuItemInfo(int page, int item, VhMenuItem *out, char *label, int labelCap,
                 char *options, int optionsCap)
{
    VhMenuItem *it = find_item(page, item);
    if (!it || !out || out->size < sizeof *out) return -1;
    vw_copy_text(label, labelCap, it->label);
    vw_copy_text(options, optionsCap, it->options);
    *out = *it;
    out->label = out->options = NULL;
    out->callback = NULL;
    out->ctx = NULL;
    return it->kind;
}

typedef struct { int page, index; VhMenuItem *item; } Use;
static void activate(void *arg)
{
    Use *use = arg;
    VhMenuItem *it = use->item;
    it->callback(use->page, use->index, it->value, it->ctx);
}

BOOL menuItemUse(int page, int item, int value)
{
    if (!vw_in_script() || calling) return FALSE;
    VhMenuItem *it = find_item(page, item);
    if (!it || it->kind == VH_ITEM_INFO || it->kind == VH_ITEM_LINK) return FALSE;
    menuItemSet(page, item, value);
    if (it->callback) {
        Use use = {page, item, it};
        calling = true;
        vw_as_script(activate, &use);
        calling = false;
    }
    return TRUE;
}
