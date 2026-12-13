#include "objectbrowser.h"
#include "spooner_spawn.h"
#include "fx.h"

static int active_category;
static uint64_t pending_model;

int objectbrowser_page(int page)
{
    return page == OBJECTBROWSER_CATEGORIES || page == OBJECTBROWSER_MODELS;
}

int objectbrowser_select_category(int category)
{
    if (category < 0 || category >= kObjectBrowserCategoryCount || !kObjectBrowserCategories[category].count)
        return 0;
    __atomic_store_n(&active_category, category, __ATOMIC_RELAXED);
    return 1;
}

int objectbrowser_count(int page)
{
    if (page == OBJECTBROWSER_CATEGORIES) return kObjectBrowserCategoryCount;
    if (page == OBJECTBROWSER_MODELS) return kObjectBrowserCategories[__atomic_load_n(&active_category, __ATOMIC_RELAXED)].count;
    return 0;
}

const char *objectbrowser_title(int page)
{
    if (page == OBJECTBROWSER_CATEGORIES) return "All objects";
    if (page == OBJECTBROWSER_MODELS) return kObjectBrowserCategories[__atomic_load_n(&active_category, __ATOMIC_RELAXED)].title;
    return 0;
}

int objectbrowser_item(int page, int row, MenuItem *item)
{
    if (row < 0 || !objectbrowser_page(page)) return 0;
    if (page == OBJECTBROWSER_CATEGORIES) {
        if (row >= kObjectBrowserCategoryCount) return 0;
        *item = (MenuItem){.type = 1, .page = OBJECTBROWSER_MODELS, .arg = row,
                           .label = kObjectBrowserCategories[row].title};
    } else {
        const ObjectBrowserCategory *cat = &kObjectBrowserCategories[__atomic_load_n(&active_category, __ATOMIC_RELAXED)];
        if (row >= cat->count) return 0;
        int index = cat->first + row;
        *item = (MenuItem){.type = 0, .action = OBJECTBROWSER_SPAWN, .arg = index,
                           .label = kObjectBrowserModels[index].name};
    }
    return 1;
}

int objectbrowser_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (page != OBJECTBROWSER_MODELS || action != OBJECTBROWSER_SPAWN ||
        arg < 0 || arg >= kObjectBrowserModelCount) return 0;
    const ObjectBrowserCategory *cat = &kObjectBrowserCategories[__atomic_load_n(&active_category, __ATOMIC_RELAXED)];
    if (arg < cat->first || arg - cat->first >= cat->count) return 0;
    uint64_t empty = 0;
    return __atomic_compare_exchange_n(&pending_model, &empty, kObjectBrowserModels[arg].hash,
                                       0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

void objectbrowser_effects_tick(void)
{
    uint64_t model = __atomic_exchange_n(&pending_model, 0, __ATOMIC_ACQUIRE);
    if (!model) return;
    /* Existing creator API. v0.6 page 73 emits action 55/index+0x100000
     * (FUN_0019f705), and frame VMA 0x7c09..0x7c50 -> 0x7ab1
     * reads the full Qword. No new game call/address here. */
    if (!spooner_spawn_request(model)) fx_sound_fail(); /* existing fx.c sound helper */
}
