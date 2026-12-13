#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "objectbrowser.h"

static uint64_t last_hash;
static int attempts, accept = 1;
extern int fx_host_fail;
int spooner_spawn_request(uint64_t model) { last_hash = model; ++attempts; return accept; }

int main(void)
{
    MenuItem item, proven = {0};
    int proven_category = -1, visited = 0;
    assert(!objectbrowser_page(72));
    assert(objectbrowser_page(OBJECTBROWSER_CATEGORIES));
    assert(!objectbrowser_select_category(-1));
    assert(!objectbrowser_select_category(kObjectBrowserCategoryCount));
    assert(objectbrowser_count(OBJECTBROWSER_CATEGORIES) == 103);
    for (int c = 0; c < kObjectBrowserCategoryCount; ++c) {
        assert(objectbrowser_item(OBJECTBROWSER_CATEGORIES, c, &item));
        assert(item.type == 1 && item.page == OBJECTBROWSER_MODELS && item.arg == c);
        assert(objectbrowser_select_category(item.arg));
        assert(strcmp(item.label, objectbrowser_title(OBJECTBROWSER_MODELS)) == 0);
        int count = objectbrowser_count(OBJECTBROWSER_MODELS);
        assert(!objectbrowser_item(OBJECTBROWSER_MODELS, -1, &item));
        assert(!objectbrowser_item(OBJECTBROWSER_MODELS, count, &item));
        for (int row = 0; row < count; ++row, ++visited) {
            assert(objectbrowser_item(OBJECTBROWSER_MODELS, row, &item));
            assert(item.type == 0 && item.action == OBJECTBROWSER_SPAWN && item.arg == visited);
            assert(item.label && item.label[0]);
            if (!strcmp(item.label, "prop_am_plywood_stack_01a")) { proven = item; proven_category = c; }
        }
    }
    assert(visited == 13407 && visited == kObjectBrowserModelCount);
    assert(proven_category > 0);
    assert(objectbrowser_select_category(0));
    assert(!objectbrowser_effects_action(OBJECTBROWSER_MODELS, proven.action, proven.arg));
    assert(objectbrowser_select_category(proven_category));
    assert(!objectbrowser_effects_action(OBJECTBROWSER_CATEGORIES, proven.action, proven.arg));
    assert(!objectbrowser_effects_action(OBJECTBROWSER_MODELS, 0, proven.arg));
    assert(objectbrowser_effects_action(OBJECTBROWSER_MODELS, proven.action, proven.arg));
    assert(!objectbrowser_effects_action(OBJECTBROWSER_MODELS, proven.action, proven.arg));
    assert(attempts == 0);
    objectbrowser_effects_tick();
    objectbrowser_effects_tick();
    assert(attempts == 1 && fx_host_fail == 0 && last_hash == UINT64_C(0x6c0da6b3a572b265));
    accept = 0;
    assert(objectbrowser_effects_action(OBJECTBROWSER_MODELS, proven.action, proven.arg));
    objectbrowser_effects_tick();
    assert(attempts == 2 && fx_host_fail == 1);
    return 0;
}
