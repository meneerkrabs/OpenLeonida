/* Generated port plan adapter: include in one translation unit on the menu thread.
 * Never insert the raw descriptor array into kPages: dynamic rows need resolution. */
#ifndef PORTGEN_MENU_ROWS_H
#define PORTGEN_MENU_ROWS_H
#include "items.h"
#include "pad.h"
#include "globals.h"

enum PortgenMode { PG_DISABLED, PG_FIXED, PG_SELECTED, PG_WIDGET, PG_DISPLAY, PG_BIND, PG_VARIANT };
typedef struct {
    int32_t source;
    enum PortgenMode mode;
    const char *page, *key;
    MenuItem item;
    int32_t allowed_args[2]; /* PG_VARIANT only; never supplied by a release file */
} PortgenRow;

static const PortgenRow portgen_rows[] = {
/* ROWS */
    {.source = -1, .mode = PG_DISABLED}
};
static const size_t portgen_count = sizeof portgen_rows / sizeof *portgen_rows - 1;

/* The owner supplies registered pages and live, long-lived state. No action
 * numbers or function pointers can be assigned through this interface. */
typedef struct { int32_t source; MenuItem item; } PortgenBinding;
static PortgenBinding portgen_bindings[sizeof portgen_rows / sizeof *portgen_rows];
static inline int portgen_bind(size_t i, int32_t source, MenuItem data) {
    if (i >= portgen_count || source < 0 || source > 255) return 0;
    const PortgenRow *r = &portgen_rows[i];
    if (r->mode != PG_BIND || (r->source >= 0 && r->source != source)) return 0;
    MenuItem item = r->item;
    if (item.type == 1) {
        if (!data.page || data.page == source || (item.page && data.page != item.page)) return 0;
        item.page = data.page;
    } else {
        if (!data.value) return 0;
        if (item.type == 3 && (data.step <= 0 || data.min >= data.max)) return 0;
        if (item.type == 4 && (!data.names || data.min || data.max < 1)) return 0;
        item.value = data.value;
        item.min = data.min;
        item.max = data.max;
        item.step = data.step;
        item.names = data.names;
    }
    portgen_bindings[i] = (PortgenBinding){source, item};
    return 1;
}

static inline int portgen_equal(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

/* selected is the LIVE source menu row, not a file index. Ask get_item for
 * the current argument/value pointer, including busy state and bounds. */
static inline int portgen_item(size_t i, int32_t selected, MenuItem *out) {
    if (i >= portgen_count || !out) return 0;
    const PortgenRow *r = &portgen_rows[i];
    if (r->mode == PG_BIND) {
        const PortgenBinding *b = &portgen_bindings[i];
        if (!b->item.type || b->source != g_page) return 0;
        *out = b->item;
        return 1;
    }
    if (r->mode == PG_DISABLED || r->source != g_page) return 0;
    if (r->mode == PG_FIXED || r->mode == PG_DISPLAY) { *out = r->item; return 1; }
    const int32_t count = page_items(r->source);
    if (selected < 0 || selected >= count) return 0;
    MenuItem live = {0};
    char scratch[256] = {0};
    if (!get_item(r->source, selected, &live, scratch) || live.type != r->item.type ||
        live.action != r->item.action) return 0;
    if (r->mode != PG_SELECTED &&
        (live.page != r->item.page || !portgen_equal(live.label, r->key))) return 0;
    if (r->mode == PG_SELECTED || r->mode == PG_VARIANT) {
        if (live.arg < 0) return 0;
        if (r->mode == PG_VARIANT && live.arg != r->allowed_args[0] && live.arg != r->allowed_args[1]) return 0;
        *out = r->item;
        out->arg = live.arg;
    } else {
        if (!live.value || live.arg != r->item.arg) return 0;
        *out = live;
        out->label = r->item.label;
        out->text = 0;
    }
    return 1;
}

/* 1: forwarded, 0: navigation refused, -1: no binding/invalid context. */
static inline int32_t portgen_dispatch(size_t i, int32_t selected, int32_t direction) {
    MenuItem item;
    if (!portgen_item(i, selected, &item)) return -1;
    switch (item.type) {
    case 0: run_action(&item); return 1;
    case 1: return pad_enter(&item, -1, 0);
    case 2: case 3: case 4:
        if (direction != 1 && direction != -1) return -1;
        change(&item, direction); return 1;
    default: return -1;
    }
}
#endif