#include "teleport_rest_menu.h"

int32_t g_tpNearestType;

static const TeleportRestPage* lookup(int32_t page)
{
    for (unsigned i = 0; i < sizeof kTeleportRestPages / sizeof kTeleportRestPages[0]; ++i)
        if (kTeleportRestPages[i].page == page) return &kTeleportRestPages[i];
    return 0;
}

int teleport_rest_menu_page(int32_t page)
{
    return lookup(page) != 0;
}

int32_t teleport_rest_menu_count(int32_t page)
{
    const TeleportRestPage* p = lookup(page);
    return p ? p->count : 0;
}

int teleport_rest_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const TeleportRestPage* p = lookup(page);
    (void)label;
    if (!p || !item || row < 0 || row >= p->count) return 0;
    *item = p->items[row];
    return 1;
}

const char* teleport_rest_menu_title(int32_t page)
{
    const TeleportRestPage* p = lookup(page);
    return p ? p->title : 0;
}

/* Pad posts; script tick drains. Separate bits keep unlike requests from overwriting one another. */
static uint32_t s_pending;

bool teleport_rest_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    if (action != 55) return false;
    uint32_t bit;
    if (page == TELEPORT_REST_VEHICLES_PAGE && arg == 6) bit = 1;
    else if (page == 45 && arg == 8) bit = 2;
    else return false;
    __atomic_fetch_or(&s_pending, bit, __ATOMIC_RELEASE);
    return true;
}

void teleport_rest_menu_tick(void)
{
    uint32_t pending = __atomic_exchange_n(&s_pending, 0, __ATOMIC_ACQ_REL);
    if (pending & 1) (void)teleport_rest_effects_action(TELEPORT_REST_VEHICLES_PAGE, 55, 6);
    if (pending & 2) (void)teleport_rest_effects_action(45, 55, 8);
    teleport_rest_effects_tick();
}
