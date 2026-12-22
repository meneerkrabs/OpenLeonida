/* SDK only: no driver helpers or access to the menu/VISE internals. */
#include "vicehook.h"
#include <assert.h>
#include <string.h>

static unsigned *steps;

static void no_wait(void)
{
    WAIT(1000);
    nativeInit(UINT64_C(0x6471F11FF69D8A77));
    uint64_t *result = nativeCall();
    assert(result && result[0] == 11 && result[1] == 22);
}

static void cleanup(void)
{
    assert(*steps == 2);
    no_wait();
    ++*steps;
    pluginsReload(); /* ignored during reload */
}

static void last(void)
{
    assert(*steps == 3);
    ++*steps;
}

static void request(void)
{
    assert(*steps == 0);
    ++*steps;
    pluginsReload();
    requestPluginReload();
    WAIT(0);
    assert(0 && "old script survived reload");
}

static void sibling(void)
{
    assert(*steps == 1);
    ++*steps;
}

BOOL reload_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    steps = module;
    if (reason == DLL_PROCESS_ATTACH) {
        unloadHandlerRegister(NULL, last);
        unloadHandlerRegister(module, NULL);
        unloadHandlerRegister(module, cleanup);
        unloadHandlerRegister(module, last);
        if (*steps == 0) {
            scriptRegister(module, request);
            scriptRegister(module, sibling);
        } else {
            assert(*steps == 5);
            ++*steps;
            requestPluginReload();
        }
    } else {
        assert(*steps == 4 || *steps == 6);
        ++*steps;
    }
    return TRUE;
}

static int sub;
static void unexpected(const char *name, const char *json, void *ctx)
{
    (void)name; (void)json; (void)ctx;
    assert(0 && "stale subscription");
}

static void later(const char *name, const char *json, void *ctx)
{
    assert(ctx == steps && !strcmp(name, "nested") && !strcmp(json, "null"));
    ++*steps;
}

static void receive(const char *name, const char *json, void *ctx)
{
    assert(ctx == steps && !strcmp(name, "shop:open.1-x_y") && !strcmp(json, "{}"));
    assert(*steps == 0 && eventUnsubscribe(sub) && !eventUnsubscribe(sub));
    assert(eventSubscribe(steps, "*", later, steps) > 0);
    assert(eventEmit("nested", NULL));
    no_wait();
    ++*steps;
}

static void order(const char *name, const char *json, void *ctx)
{
    assert(ctx == steps);
    if (*steps == 1) assert(!strcmp(name, "shop:open.1-x_y"));
    else if (*steps == 2) assert(!strcmp(name, "two") && !strcmp(json, "2"));
    else assert(*steps == 4 && !strcmp(name, "nested"));
    ++*steps;
}

static void after_delivery(void)
{
    assert(*steps == 3);
    ++*steps;
}

BOOL events_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    steps = module;
    char name[] = "shop:open.1-x_y", json[] = "{}";
    assert(!eventSubscribe(NULL, name, receive, steps));
    assert(!eventSubscribe(module, name, NULL, steps));
    assert(!eventSubscribe(module, "bad name", receive, steps));
    assert(eventSubscribe(module, name, receive, steps) > 0);
    sub = eventSubscribe(module, "*", unexpected, steps);
    assert(sub > 0 && eventSubscribe(module, "*", order, steps) > 0);
    assert(eventEmit(name, json));
    *name = *json = 'x';
    assert(eventEmit("two", "2"));
    scriptRegister(module, after_delivery);
    return TRUE;
}

static void key(DWORD vk, WORD repeats, BYTE scan, BOOL extended, BOOL alt, BOOL was, BOOL up)
{
    VhPad pad;
    if (*steps == 0) {
        assert(vk == 65 && repeats == 3 && scan == 30 && extended && alt && was && !up);
        assert(getPadState(&pad) && pad.buttons == 0x1000);
        no_wait();
    } else {
        assert(repeats == 1 && !scan && !extended && !alt && up == was);
        assert(vk == ((*steps & 1) ? 0xc3u : 0xc9u)); /* A, left trigger */
        assert(up == (*steps > 2));
        if (*steps == 4) keyboardHandlerUnregister(key);
    }
    ++*steps;
}

BOOL keys_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    steps = module;
    keyboardHandlerRegister(NULL);
    keyboardHandlerRegister(key);
    keyboardHandlerRegister(key);
    char name[16] = "shop";
    assert(!inputOwnerPush(NULL, name, 0) && !inputOwnerPush(module, "", 0));
    int a = inputOwnerPush(module, name, VH_BLOCK_KEYBOARD);
    int b = inputOwnerPush(module, "modal", VH_BLOCK_PAD_NAV);
    int c = inputOwnerPush(module, "help", 0);
    assert(a && b && c && inputOwnerIsTop(c) && !inputOwnerIsTop(a));
    assert(inputOwnerPop(b) && !inputOwnerPop(b) && inputOwnerPop(c));
    name[0] = 0;
    assert(inputOwnerTop(name, sizeof name) == a && !strcmp(name, "shop"));
    return TRUE;
}

static void pause_pick(int id, void *ctx)
{
    int *data = ctx;
    assert(id == data[0]);
    nativeInit(UINT64_C(0x6471F11FF69D8A77));
    assert(!nativeCall()); /* owner UI context, not a script */
    assert(pauseRowPass(id, ++data[3] == 1));
}

static void setting_pick(int id, void *ctx)
{
    int *data = ctx;
    assert(id == data[2] && settingsRowRemove(id));
    ++data[3];
}

BOOL rows_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    int *data = module;
    assert(!pauseRowAdd("", NULL, NULL, NULL));
    assert(!pauseRowAdd("bad", "text\n", NULL, NULL));
    data[0] = pauseRowAdd("test", "details", pause_pick, data);
    data[1] = settingsSectionAdd("test");
    assert(!settingsRowAdd(data[0], "bad", NULL, NULL));
    data[2] = settingsRowAdd(data[1], "setting", setting_pick, data);
    assert(data[0] && data[1] && data[2]);
    int temp = pauseRowAdd("another", NULL, NULL, NULL);
    assert(temp && pauseRowRemove(temp) && !pauseRowRemove(temp));
    VhPauseRowInfo info;
    assert(pauseRowInfo(data[0], &info) && !info.inList);
    int other = settingsSectionAdd("remove");
    assert(other && settingsSectionRemove(other));
    return TRUE;
}

static int page;
static void act(int id, int item, int value, void *ctx)
{
    assert(id == page && item == 0 && value == 1 && ctx == steps);
    no_wait();
    ++*steps;
}

static void select_item(void)
{
    assert(menuTakeOpen() == page && !menuTakeOpen());
    uint32_t version = menuRegistryVersion();
    assert(menuItemSet(page, 0, 0) && !*steps && menuRegistryVersion() != version);
    nativeInit(UINT64_C(0x6471F11FF69D8A77));
    assert(menuItemUse(page, 0, 1) && *steps == 1);
    assert(nativeCall()); /* outer staging survived a nested native and WAIT */
    assert(!menuItemUse(page, 1, 0) && !menuItemUse(page, 2, 0));
    assert(menuItemSet(page, 3, 99) && menuItemSet(page, 4, -1));
    VhMenuItem copy = {.size = sizeof copy};
    char text[16], options[16];
    assert(menuItemInfo(page, 0, &copy, text, sizeof text, NULL, 0) == VH_ITEM_TOGGLE);
    assert(!copy.callback && !copy.ctx && !copy.label && !strcmp(text, "Toggle") && copy.value == 1);
    assert(menuItemInfo(page, 3, &copy, NULL, 0, options, sizeof options) == VH_ITEM_CHOICE);
    assert(!copy.options && !strcmp(options, "A\nB") && copy.value == 1);
    assert(menuItemInfo(page, 4, &copy, NULL, 0, NULL, 0) == VH_ITEM_SLIDER && copy.value == 5);
}

BOOL menu_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    steps = module;
    assert(!menuPageAdd(NULL, "bad") && !menuPageAdd(module, ""));
    page = menuPageAdd(module, "Options");
    assert(page > 0);
    char label[] = "Toggle", options[] = "A\nB";
    VhMenuItem item = {.size = sizeof item, .label = label, .kind = VH_ITEM_TOGGLE,
                       .value = 1, .callback = act, .ctx = steps};
    assert(menuItemAdd(page, &item) == 0);
    item.kind = VH_ITEM_INFO;
    assert(menuItemAdd(page, &item) == 1);
    item.kind = VH_ITEM_LINK;
    assert(menuItemAdd(page, &item) == -1);
    item.link = page;
    assert(menuItemAdd(page, &item) == 2);
    item.kind = VH_ITEM_CHOICE;
    assert(menuItemAdd(page, &item) == -1);
    item.options = options;
    assert(menuItemAdd(page, &item) == 3);
    item.kind = VH_ITEM_SLIDER;
    assert(menuItemAdd(page, &item) == -1);
    item.min = 5; item.max = 15; item.step = 2;
    assert(menuItemAdd(page, &item) == 4);
    *label = *options = 0;
    int id;
    char title[16];
    assert(menuPageList(&id, 1) == 1 && id == page);
    assert(menuPageInfo(id, title, sizeof title) == 5 && !strcmp(title, "Options"));
    assert(menuPageOpen(page));
    scriptRegister(module, select_item);
    return TRUE;
}
