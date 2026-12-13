#include "gamemods_menu.h"
#include "fx.h"

int32_t gGamemodsWebBroweser = 1;
int32_t gGamemodsCustomTv;

/* One request mailbox, last write wins as in the v0.6 pending word. Page is
 * kept in the key: the dispatcher action numbers overlap other modules. */
static uint64_t pending;

static const GamemodsPage* lookup(int32_t page)
{
    for (unsigned i = 0; i < GAMEMODS_PAGE_COUNT; ++i)
        if (kGamemodsPages[i].page == page) return &kGamemodsPages[i];
    return 0;
}

int gamemods_menu_page(int32_t page) { return lookup(page) != 0; }

int32_t gamemods_menu_count(int32_t page)
{
    const GamemodsPage* p = lookup(page);
    return p ? p->count : 0;
}

int gamemods_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const GamemodsPage* p = lookup(page);
    (void)label;
    if (!item || !p || row < 0 || row >= p->count) return 0;
    *item = p->items[row];
    return 1;
}

const char* gamemods_menu_title(int32_t page)
{
    const GamemodsPage* p = lookup(page);
    return p ? p->title : 0;
}

bool gamemods_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    const GamemodsPage* p = lookup(page);
    if (!p || !action) return false;
    for (int32_t i = 0; i < p->count; ++i) {
        const MenuItem* r = &p->items[i];
        if (r->action == action && r->arg == arg) {
            const uint64_t key = ((uint64_t)(uint32_t)page << 40) | ((uint64_t)action << 32) | (uint32_t)arg;
            __atomic_store_n(&pending, key, __ATOMIC_RELEASE);
            return true;
        }
    }
    return false;
}

void gamemods_menu_tick(void)
{
    const uint64_t key = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (key) {
        if (gamemods_effects_action((int32_t)(key >> 40), (uint8_t)(key >> 32), (int32_t)(uint32_t)key))
            fx_sound_ok();
        else
            fx_sound_fail();
    }
    gamemods_effects_tick();
}
