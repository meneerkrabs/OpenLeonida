/* Only public source headers; no driver, clock, game or renderer access. */
#include "gameui.h"
#include "vicehook.h"
#include <assert.h>
#include <string.h>
#include <math.h>

_Static_assert(sizeof(vise_core_status_info_t) == 40 &&
               offsetof(vise_core_status_info_t, tick_count) == 24, "status prefix");
_Static_assert(sizeof(vise_gameui_phone_state_v1) == 128 &&
               offsetof(vise_gameui_phone_state_v1, home_fill_generation) == 32 &&
               offsetof(vise_gameui_phone_state_v1, overlay_token) == 56 &&
               offsetof(vise_gameui_phone_state_v1, overlay_label) == 64, "lifecycle");
#define SLOT(field, offset) _Static_assert(offsetof(VwGameUi, field) == offset, #field)
SLOT(ctx, 16);
SLOT(phone_app_add, 144);
SLOT(phone_app_remove, 152);
SLOT(picture_load, 288);
SLOT(picture_release, 296);
SLOT(phone_is_open, 336);
SLOT(phone_app_poll, 384);
SLOT(unused4, 392);
SLOT(picture_rgba, 592);
SLOT(unused5, 600);
SLOT(phone_screen_state, 632);
SLOT(phone_overlay_set, 640);
_Static_assert(sizeof(VwGameUi) == 648, "v7 Game UI prefix");

static uint32_t *ids;
static void apps(void)
{
    VwGameUi a = {0};
    vise_core_status_info_t s = {.size = sizeof s};
    assert(vise_core_get_status(&s) && s.state == 2 && s.tick_count == 1);
    assert(vise_core_get_gameui_api(&a, 392) && a.size == 392 && a.available && a.version == 1);
    assert(a.ctx && a.phone_app_add && a.phone_app_remove && a.phone_is_open && a.phone_app_poll);
    assert(!a.picture_rgba && !a.phone_screen_state && !a.phone_overlay_set);
    int32_t open = -1;
    assert(a.phone_is_open(a.ctx, &open) == VISE_OK && !open);
    uint32_t id = 42;
    assert(a.phone_app_add(a.ctx, "x", "x", 0, &id) == VISE_ERR_INVALID_ARG && !id);
    assert(a.phone_app_add(a.ctx, "pandamart.phone", "PandaMart", 17, ids) == VISE_ERR_UNAVAILABLE);
    assert(a.phone_app_add(a.ctx, "pandakea.phone", "Pandakea", 18, ids+1) == VISE_ERR_UNAVAILABLE);
    assert(ids[0] && ids[1] && ids[0] != ids[1]);
    assert(a.phone_app_add(a.ctx, "pandamart.phone", NULL, 19, &id) == VISE_ERR_UNAVAILABLE && id == ids[0]);
    WAIT(0);
    assert(vise_core_get_gameui_api(&a, sizeof a) && a.phone_screen_state && a.phone_overlay_set);
    assert(a.phone_is_open(a.ctx, &open) == VISE_OK && open);
    vise_gameui_phone_state_v1 state = {.size = 127};
    assert(a.phone_screen_state(a.ctx, &state) == VISE_ERR_INVALID_ARG);
    state.size = sizeof state;
    assert(!a.phone_screen_state(a.ctx, &state) && state.home_active && state.home_fill_generation == 1);
    assert(state.focused_app_kind == 1 && state.focused_app_id == ids[0] && state.focused_slot >= 0);
    assert(!a.phone_app_poll(a.ctx, ids[0], &id) && !id); /* highlight is not a launch */
    WAIT(0);
    assert(!a.phone_app_poll(a.ctx, ids[1], &id) && !id);
    assert(!a.phone_app_poll(a.ctx, ids[0], &id) && id == ids[0]);
    assert(!a.phone_app_poll(a.ctx, ids[0], &id) && !id);
    assert(a.phone_overlay_set(a.ctx, 0, 1, NULL) == VISE_ERR_INVALID_ARG);
    assert(!a.phone_overlay_set(a.ctx, ids[0], 1, "PandaMart"));
    assert(a.phone_overlay_set(a.ctx, ids[1], 0, NULL) == VISE_ERR_NOT_FOUND);
    assert(!a.phone_screen_state(a.ctx, &state) && state.native_overlay_busy);
    assert(state.overlay_token == ids[0] && state.focused_app_kind == 2);
    assert(!strcmp(state.overlay_label, "PandaMart"));
    WAIT(0);
    assert(!a.phone_screen_state(a.ctx, &state) && !state.home_active && !state.overlay_token);
    assert(state.home_clear_generation == 1 && state.focused_slot == -1);
    assert(a.phone_overlay_set(a.ctx, ids[0], 1, NULL) == VISE_ERR_UNAVAILABLE);
    assert(!a.phone_app_remove(a.ctx, ids[0]));
    assert(a.phone_app_poll(a.ctx, ids[0], &id) == VISE_ERR_NOT_FOUND && !id);
}

BOOL apps_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        ids = module;
        scriptRegister(module, apps);
    }
    return TRUE;
}

static uint64_t *icons;
static void pictures(void)
{
    VwGameUi a = {0};
    assert(vise_core_get_gameui_api(&a, 600) && a.size == 600);
    assert(a.picture_load && a.picture_release && a.picture_rgba && !a.phone_screen_state);
    uint8_t px[] = {4, 3, 2, 1};
    uint64_t key = 123;
    assert(a.picture_rgba(a.ctx, "x", UINT32_MAX, 1, px, 4, &key) && !key);
    assert(a.picture_rgba(a.ctx, "x", 1, 1, px, 3, &key) && !key);
    assert(a.picture_load(a.ctx, "../icon.png", "bad", &key) && !key);
    assert(a.picture_load(a.ctx, "bad.png", "bad", &key) && !key);
    assert(!a.picture_load(a.ctx, "icon.png", "shop", icons) && icons[0]);
    assert(a.picture_load(a.ctx, "icon.png", "shop", &key) && !key);
    assert(!a.picture_rgba(a.ctx, "kea", 1, 1, px, 4, icons+1) && icons[1] != icons[0]);
    px[0] = 9;
    uint32_t id;
    assert(a.phone_app_add(a.ctx, "shop", NULL, icons[0], &id) == VISE_ERR_UNAVAILABLE && id);
    assert(a.picture_release(a.ctx, icons[0]) == VISE_ERR_UNAVAILABLE);
    WAIT(0);
    assert(!a.picture_rgba(a.ctx, "kea", 1, 1, px, 4, &key) && key == icons[1]);
    assert(!a.phone_app_remove(a.ctx, id) && !a.picture_release(a.ctx, icons[0]));
    assert(a.picture_release(a.ctx, icons[0]) == VISE_ERR_NOT_FOUND);
    assert(a.phone_app_add(a.ctx, "old", NULL, icons[0], &id) != VISE_OK && !id);
}

BOOL picture_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        icons = module;
        scriptRegister(module, pictures);
    }
    return TRUE;
}

static int *stock_data;
static void stock_script(void)
{
    int *data = stock_data;
    assert(!phoneScreenOpen() && !phoneHomeGeneration() && !phoneHomeApps(NULL, 0));
    assert(phoneThreads(NULL, 0) == -1 && phoneContacts(NULL, 0) == -1);
    assert(phoneAppAdd(99, 22));
    WAIT(0);
    uint32_t ids[2] = {0, 98}, flags[2];
    assert(phoneScreenOpen() && phoneFocusedApp() == 7);
    assert(phoneHomeStatus(NULL, NULL, 0) == 2);
    assert(phoneHomeStatus(ids, NULL, 1) == -1 && !ids[0]);
    assert(phoneHomeStatus(NULL, flags, 1) == -1 && phoneHomeApps(ids, -1) == -1);
    assert(phoneHomeApps(ids, 1) == 2 && ids[0] == 7 && ids[1] == 98);
    assert(phoneHomeStatus(ids, flags, 2) == 2 && ids[1] == 8 && flags[1] == VH_PHONE_TILE_BADGE);
    assert(!phoneAppAdd(7, 42));
    data[0] = phoneHomeGeneration();
    VhPhoneThread threads[2];
    assert(phoneThreads(threads, 2) == 2 && threads[0].thread == 12 && threads[1].thread == 11);
    assert(threads[0].messages == 2 && threads[0].unread == 1 && threads[0].newest == 52);
    assert(!threads[1].newest && phoneMessages(12, ids, 2) == 2 && ids[0] == 51 && ids[1] == 52);
    assert(phoneMessages(19, NULL, 0) == -1 && phoneMessages(11, NULL, 0) == 0);
    assert(phoneMessageState(52) == 0x401020 && phoneMessageState(53) == -1);
    VhPhoneSim sim;
    VhPhoneContact contact;
    assert(phoneSims(&sim, 1) == 2 && sim.sim == 3 && sim.newest == 12);
    assert(phoneSimThreads(3, ids, 1) == 2 && ids[0] == 12 && phoneSimThreads(4, NULL, 0) == 1);
    assert(phoneSimThreads(5, NULL, 0) == -1 && phoneMessages(12, NULL, 1) == -1);
    assert(phoneContacts(&contact, 1) == 1 && contact.simCount == 2 && contact.sims[1] == 4);
    WAIT(0);
    assert(phoneHomeGeneration() == data[0] + 1 && phoneHomeStatus(ids, flags, 2) == 2 && !flags[1]);
    WAIT(0);
    assert(!phoneScreenOpen() && phoneHomeApps(NULL, 0) == 2);
    WAIT(0);
    assert(phoneHomeGeneration() == data[0] + 2 && phoneFocusedApp() == 99);
}

BOOL stock_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        stock_data = module;
        scriptRegister(module, stock_script);
    }
    return TRUE;
}

static int *hud_data;
static void hud_script(void)
{
    int *data = hud_data;
    char buf[64];
    assert(!hudObjective("", 0) && !hudObjective("bad\n", 0) && !hudObjective("bad", 60001));
    assert(!hudObjective("shop", 0) && !hudObjectiveClear());
    assert(hudObjectiveGet(buf, sizeof buf) == 5 && !strcmp(buf, "story"));
    assert(textLabelGet(52, buf, sizeof buf) == 6 && !strcmp(buf, "Parcel"));
    assert(textLabelSet(52, "é!") && textLabelGet(52, buf, 2) == 3 && !*buf);
    textLabelClear(52);
    assert(textLabelGet(52, buf, sizeof buf) == 6 && !strcmp(buf, "Parcel"));
    for (unsigned i = 1; i <= 256; ++i) assert(textLabelSet(i, "test"));
    assert(!textLabelSet(257, "overflow") && textLabelSet(52, "Shop"));
    assert(!hudHint(NULL, "bad", 0) && !hudSubtitle("bad", 30001));
    assert(!hudNotice(7, "bad", 1) && !hudNotice(VH_NOTICE_TIP, "bad", 61));
    char body[] = "Collect order";
    data[0] = hudHint("Shop", body, .5f);
    data[1] = (int)hudSubtitle(body, 500);
    data[2] = hudNotice(VH_NOTICE_TIP, body, 1);
    data[3] = hudPrompt("Accept");
    data[4] = hudPromptFor("Decline", 55);
    body[0] = 'x';
    for (int i = 0; i < 5; ++i) assert(data[i] > 0);
    assert(!hudPromptPressed(data[3]) && hudPromptShown(data[4]));
    assert(hudSubtitleCount() == 1 && hudMessageStatus(data[2]) == 0);
    hudNoticeClear(VH_NOTICE_TOAST, data[2]); /* wrong type */
    WAIT(0);
    assert(hudMessageStatus(data[0]) == 42 && hudObjective("shop", 1));
    assert(hudPromptPressed(data[4]) && !hudPromptPressed(data[3]));
    hudPromptDelete(data[3]);
    assert(!hudPromptShown(data[3]) && hudPromptShown(data[4]));
    WAIT(0);
    assert(!hudPromptPressed(data[4]) && !hudObjectiveGet(buf, sizeof buf));
    assert(hudObjective("second", 0) && hudObjectiveClear());
    assert(!hudMessageStatus(data[0]) && !hudSubtitleClear((uint32_t)data[1]));
    assert(hudSubtitleCount() == 1 && hudSubtitleClear(hudSubtitle("test", 10)));
    int hint = hudHint(NULL, "Done", 1);
    assert(hint && hudMessageStatus(hint));
    hudHintClear(hint);
    assert(!hudMessageStatus(hint));
    hudNoticeClear(VH_NOTICE_TIP, data[2]);
}

BOOL hud_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        hud_data = module;
        scriptRegister(module, hud_script);
    }
    return TRUE;
}

static int *dialogs_data;
static void dialogs_script(void)
{
    int *data = dialogs_data;
    assert(!alertOpen("", "body", NULL) && !alertOpen("a", "\t", NULL));
    assert(!alertOpen("a", "body", "1\n2\n3\n4\n5") && !alertOpen("a", "body", "1\n\n2"));
    char title[] = "Checkout";
    for (int i = 0; i < 8; ++i) {
        data[i] = alertOpen(title, "Confirm\norder", i ? NULL : "Buy\nCancel");
        assert(data[i] && alertState(data[i]) == 1);
    }
    title[0] = 'x';
    assert(!alertOpen("full", "body", NULL));
    WAIT(0);
    assert(alertState(data[0]) == 2 && !alertOpen("unread", "body", NULL));
    assert(!alertUpdate(data[0], NULL, "", NULL));
    assert(alertUpdate(data[0], NULL, "Again", NULL) && alertState(data[0]) == 3);
    assert(alertPoll(data[0]) == 2 && !alertPoll(data[0]));
    WAIT(0);
    assert(alertPoll(data[0]) == 1 && alertPoll(data[1]) == 1);
    data[8] = alertOpen("Next", "Sale", "");
    assert(data[8] > data[7] && alertState(data[0]) == -1 && alertPoll(data[0]) == -1);
    assert(!alertState(data[1]) && alertClose(data[1]) && !alertClose(data[1]));
}

BOOL dialogs_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        dialogs_data = module;
        scriptRegister(module, dialogs_script);
    }
    return TRUE;
}

static int *map_data;
static void map_script(void)
{
    int *data = map_data;
    Entity van = {1, 2};
    assert(!mapMarkerAddForEntity((Entity){1, 3}, 1));
    assert(!mapMarkerAdd((Vector3){.x = NAN}, 0));
    data[0] = mapMarkerAddForEntity(van, VH_MARKER_OBJECTIVE);
    data[1] = mapMarkerAdd((Vector3){.x = 42}, VH_MARKER_WAYPOINT);
    assert(data[0] && data[1] && !mapMarkerName(-1, 9));
    assert(mapMarkerName(data[0], 52) && mapMarkerColour(data[0], VH_MARKER_COLOUR_RED));
    assert(!mapMarkerScale(data[0], NAN) && !mapMarkerScale(data[0], 11));
    assert(mapMarkerScale(data[0], 2));
    assert(pictureDictionaryLoad("other") == -1 && pictureDictionaryLoad("shop") == 0);
    assert(!mapSpriteAdd("shop", "bag") && !uiPictureSwap(88, "shop", "bag"));
    WAIT(0);
    assert(pictureDictionaryLoad("shop") == 1 && !mapSpriteAdd("shop", "unknown"));
    data[2] = (int)mapSpriteAdd("shop", "bag");
    assert(data[2] && mapMarkerSprite(data[0], (uint32_t)data[2]));
    VhMarkerInfo info;
    assert(mapMarkerInfo(data[0], &info) && info.scale == 2 && info.style == VH_MARKER_OBJECTIVE);
    assert(info.sprite == (uint32_t)data[2]);
    assert(mapSpriteSwap(77, "shop", "bag") && uiPictureSwap(88, "shop", "bag"));
    assert(phoneAppAdd(24, 88));
    WAIT(0);
    assert(mapMarkerMove(data[0], (Vector3){.x = 7}));
    assert(mapMarkerRemove(data[1]) && !mapMarkerInfo(data[1], &info));
    mapSpriteRestore(77);
    uiPictureRestore(88);
    WAIT(0);
    mapSpriteRestore(0);
    assert(mapMarkerRemove(data[0]) && !mapMarkerRemove(data[0]));
}

BOOL map_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        map_data = module;
        scriptRegister(module, map_script);
    }
    return TRUE;
}

static int *capture_data;
static void capture_script(void)
{
    int *data = capture_data;
    VhMouse mouse = {.size = sizeof mouse};
    VhPad pad;
    assert(getMouseState(&mouse) && mouse.buttons == 3 && mouse.wheel == 120);
    assert(getPadState(&pad) && pad.buttons == 0x5001);
    char buf[5];
    assert(keyToText('A', buf, sizeof buf) == 1 && !strcmp(buf, "A"));
    assert(keyToText('B', buf, 2) == 2 && !*buf);
    assert(keyToText('B', buf, 3) == 2 && !strcmp(buf, "é"));
    assert(!keyToText(0xc3, buf, 3) && !keyToText(256, buf, 3));
    blockGameKey('A');
    blockGameKey(-1);
    blockGameInput(VH_BLOCK_PAD_NAV);
    blockGameInput(VH_BLOCK_MOUSE);
    WAIT(0);
    assert(!getMouseState(&mouse) && !mouse.x && !mouse.inside);
    assert(keyToText('A', buf, 3) == 1 && !strcmp(buf, "a"));
    data[0] = inputOwnerPush(data, "Store", VH_BLOCK_KEYBOARD);
    assert(data[0]);
    WAIT(0);
    assert(inputOwnerPop(data[0]));
}

BOOL capture_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        capture_data = module;
        scriptRegister(module, capture_script);
    }
    return TRUE;
}

static int *claims_data;
static void claims_script(void)
{
    int *data = claims_data;
    int keys[] = {16, 'S', 16};
    assert(!inputClaim(NULL, NULL, keys, 2, NULL) && !inputClaim(data, NULL, keys, 4, NULL));
    char who[] = "Shop", desc[] = "Cart", buf[512];
    data[0] = inputClaim(data, who, keys, 2, desc);
    who[0] = desc[0] = 'x';
    keys[0] = 'S';
    keys[1] = 16;
    int second = inputClaim(data, "Other", keys, 3, "Show");
    assert(data[0] && second && inputConflicts(second, buf, sizeof buf) == 1);
    assert(!strcmp(buf, "Shop: Cart") && inputConflicts(data[0], NULL, 0) == 1);
    int length = inputClaimsText(buf, sizeof buf);
    assert(length == (int)strlen(buf));
    assert(strstr(buf, "Cart") && strstr(buf, "Show") && strstr(buf, "--"));
    inputRelease(second);
    assert(inputConflicts(second, NULL, 0) == -1 && !inputConflicts(data[0], buf, sizeof buf));
    assert(!setHookKey(VH_KEY_CONSOLE, getHookKey(VH_KEY_RELOAD)));
    assert(!setHookKey(-1, 0) && !setHookKey(VH_KEY_RELOAD, 0xc3));
    assert(setHookKey(VH_KEY_CONSOLE, 113) && setHookKey(VH_KEY_RELOAD, 112));
    keys[0] = 112;
    int shortcut = inputClaim(data, NULL, keys, 1, "F1");
    assert(inputConflicts(shortcut, buf, sizeof buf) == 1 && strstr(buf, "reload plugins"));
    WAIT(0);
    assert(getHookKey(VH_KEY_RELOAD) == 112);
}

BOOL claims_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        claims_data = module;
        scriptRegister(module, claims_script);
    }
    return TRUE;
}
