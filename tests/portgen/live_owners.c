/* Real source rows; the recording boundaries never run game effects. */
#include <assert.h>
#include <string.h>
#include "menu_rows.h"
#include "patches_menu.h"
#include "stats_menu.h"
#include "tables.h"
#include "globals.h"

LabelEntry g_lbl[64];
int32_t g_lblNext;
bool g_lblQuiet;

int32_t g_page, g_visVignette, g_visDarkEdges, g_visDof, g_visLensFlare;
int32_t g_wxHold, g_wxWind, g_wxClouds, g_ncReq;
ControlBlock *g_args;
static int corrupt, seen_arg;
static int32_t *seen_value;

int32_t page_items(int32_t page) {
    if (page == 30) return sizeof kWeatherPage / sizeof kWeatherPage[0];
    if (page == STATS_MENU_PAGE) return stats_menu_count(page);
    return patches_menu_count(page);
}
int get_item(int page, int row, MenuItem *item, char *scratch) {
    if (page == 30) *item = kWeatherPage[row];
    else if (page == STATS_MENU_PAGE) {
        if (!stats_menu_item(page, row, item, scratch)) return 0;
    } else if (!patches_menu_item(page, row, item, scratch)) return 0;
    if (corrupt) item->arg = 99;
    return 1;
}
void run_action(const MenuItem *item) {
    assert(stats_menu_action(g_page, item->action, item->arg));
    stats_menu_tick();
}
int stats_effects_action(int32_t page, uint8_t action, int32_t arg) {
    assert(page == STATS_MENU_PAGE && action == 44 && !seen_arg);
    seen_arg = arg;
    return 1;
}
void stats_effects_tick(void) {}
void change(const MenuItem *item, int32_t direction) {
    assert(direction == 1 && !seen_value);
    seen_value = item->value;
}
int pad_enter(const MenuItem *item, int source, int row) {
    (void)item; (void)source; (void)row;
    assert(0);
    return 0;
}

static size_t lookup(int page, const char *key) {
    for (size_t i = 0; i < portgen_count; ++i)
        if (portgen_rows[i].source == page && !strcmp(portgen_rows[i].key, key)) return i;
    assert(0);
    return portgen_count;
}
static void check(int page, const char *key, int row, int32_t *value, int arg) {
    size_t i = lookup(page, key);
    g_page = page;
    seen_value = 0;
    seen_arg = 0;
    corrupt = 1;
    assert(portgen_dispatch(i, row, 1) == -1);
    corrupt = 0;
    assert(portgen_dispatch(i, row, 1) == 1);
    assert(seen_value == value && seen_arg == arg);
}
int main(void) {
    check(104, "No Dark Edges", 7, &g_visDarkEdges, 0);
    check(104, "No Vignette", 9, &g_visVignette, 0);
    check(104, "No depth of field", 10, &g_visDof, 0);
    check(104, "No lens flare", 11, &g_visLensFlare, 0);
    check(30, "Clouds", 3, &g_wxClouds, 0);
    assert(portgen_dispatch(lookup(30, "Clouds"), 7, 1) == -1); /* weather preset */
    check(97, "Criminal profile", 4, &g_statsLuciaProfile, 0);
    check(97, "Criminal profile", 12, &g_statsJasonProfile, 0);
    check(97, "Max health", 6, &g_statsLuciaHealth, 0);
    check(97, "Max health", 14, &g_statsJasonHealth, 0);
    check(97, "Max stamina", 7, &g_statsLuciaStamina, 0);
    check(97, "Max stamina", 15, &g_statsJasonStamina, 0);
    check(97, "Max melee stamina", 8, &g_statsLuciaMelee, 0);
    check(97, "Max melee stamina", 16, &g_statsJasonMelee, 0);
    check(97, "Max focus", 9, &g_statsLuciaFocus, 0);
    check(97, "Max focus", 17, &g_statsJasonFocus, 0);
    check(97, "Reset profile", 5, 0, 2);
    check(97, "Reset profile", 13, 0, 10);
    check(97, "Max all", 10, 0, 1);
    check(97, "Max all", 18, 0, 9);
    assert(portgen_dispatch(lookup(97, "Max all"), 5, 1) == -1); /* same command, other label */
    assert(portgen_dispatch(lookup(97, "Max health"), 7, 1) == -1);
    return 0;
}
