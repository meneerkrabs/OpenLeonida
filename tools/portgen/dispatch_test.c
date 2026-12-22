/* Host-only boundary spies: no game, network, filesystem or real pad input. */
#include <assert.h>
#include "menu_rows.h"

int32_t g_page;
char g_settings_status[64];
static int calls, reached, busy;
static int32_t slot;
static MenuItem seen;
static const PortgenRow *active;

void run_action(const MenuItem *item) { ++calls; reached = 0; seen = *item; }
int pad_enter(const MenuItem *item, int source, int row) {
    assert(source == -1 && row == 0);
    ++calls; reached = 1; seen = *item; return 1;
}
void change(const MenuItem *item, int32_t direction) {
    assert(item->value == &slot && direction == 1);
    ++calls; reached = 2; seen = *item;
}
int32_t page_items(int32_t page) { assert(page == g_page); return 5; }
int get_item(int page, int index, MenuItem *item, char *scratch) {
    assert(page == g_page && index == 3 && scratch);
    *item = active->item;
    item->label = active->key;
    if (active->mode == PG_SELECTED) item->arg = 1; /* file index differs from row */
    else if (active->mode == PG_VARIANT) item->arg = active->allowed_args[0];
    else item->value = &slot;
    if (busy) item->type = 5;
    return 1;
}

/* Shared by the standalone C test and the linked Rust host probe. */
int32_t portgen_test_callback(size_t i, int32_t selected, int32_t direction) {
    assert(i < portgen_count && selected == 3 && direction == 1);
    active = &portgen_rows[i];
    calls = busy = 0;
    g_page = -1;
    assert(portgen_dispatch(i, selected, direction) == -1 && calls == 0);
    g_page = active->source;
    if (active->mode == PG_DISABLED) {
        assert(portgen_dispatch(i, selected, direction) == -1 && calls == 0);
        return -1;
    }
    int expected_page = active->item.page;
    if (active->mode == PG_DISPLAY) {
        MenuItem item;
        assert(portgen_item(i, selected, &item) && item.text == g_settings_status);
        assert(portgen_dispatch(i, selected, direction) == -1 && calls == 0);
        return -1;
    }
    if (active->mode == PG_BIND) {
        static const char *const names[] = {"a", "b"};
        if (g_page < 0) g_page = 242; /* host fixture only */
        assert(!portgen_bind(i, g_page, (MenuItem){0}));
        assert(portgen_dispatch(i, selected, direction) == -1 && calls == 0);
        if (active->item.type == 1 && !expected_page) expected_page = 241;
        MenuItem data = {.value=&slot, .min=0, .max=1, .step=1, .names=names, .page=expected_page};
        assert(portgen_bind(i, g_page, data));
    }
    if (active->mode == PG_WIDGET || active->mode == PG_SELECTED || active->mode == PG_VARIANT) {
        assert(portgen_dispatch(i, -1, direction) == -1);
        assert(portgen_dispatch(i, 5, direction) == -1);
        busy = 1;
        assert(portgen_dispatch(i, selected, direction) == -1 && calls == 0);
        busy = 0;
    }
    assert(portgen_dispatch(i, selected, direction) == 1 && calls == 1);
    assert(reached == (active->item.type > 1 ? 2 : active->item.type));
    assert(seen.type == active->item.type && seen.action == active->item.action);
    assert(seen.page == expected_page && portgen_equal(seen.label, active->item.label));
    assert(seen.arg == (active->mode == PG_SELECTED ? 1 :
                        active->mode == PG_VARIANT ? active->allowed_args[0] : active->item.arg));
    return (int32_t)i;
}

#ifndef PORTGEN_LINKED
int main(void) {
    assert(portgen_dispatch(portgen_count, 3, 1) == -1);
    for (size_t i = 0; i < portgen_count; ++i) (void)portgen_test_callback(i, 3, 1);
    return 0;
}
#endif