#include "settings_hotkeys_menu.h"
#include "fx.h"
#include "globals.h"
#include "self_menu.h"
#include "settings.h"

/* v0.6 action 48: .text 0xabdb3 calls 0xacaff, which copies the 17 words
 * at 0x116430 into LAY2+4. Open defaults retain the current initial layout;
 * the explicit Reset uses those v0.6 words. */
int32_t g_olMenuWidth = 805, g_olHeaderHeight = 173, g_olRowHeight = 64, g_olCornerRadius;
int32_t g_olHeaderImages = 1, g_olLinkText, g_olFooter, g_olRowIcons = 1;
int32_t g_olVersionText = 1, g_olBlur, g_olAnimations = 1;
/* v0.6 .data 0x11a0f0 and 0x11a100..0x11a108 */
int32_t g_olHotkeysOff = 1, g_olHotkeyFirstPerson = 5, g_olHotkeyBoost, g_olHotkeyNoClip = 2;

static const OlSettingsHotkeysPage* find_page(int32_t page)
{
    for (unsigned i = 0; i < sizeof kSettingsHotkeysPages / sizeof *kSettingsHotkeysPages; ++i)
        if (kSettingsHotkeysPages[i].page == page) return &kSettingsHotkeysPages[i];
    return 0;
}

int settings_hotkeys_menu_page(int32_t page) { return find_page(page) != 0; }
int32_t settings_hotkeys_menu_count(int32_t page)
{
    const OlSettingsHotkeysPage* p = find_page(page);
    return p ? (int32_t)p->menu.count : 0;
}
int settings_hotkeys_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const OlSettingsHotkeysPage* p = find_page(page);
    (void)label;
    if (!p || !item || row < 0 || (uint64_t)row >= p->menu.count) return 0;
    *item = p->menu.items[row];
    return 1;
}
const char* settings_hotkeys_menu_title(int32_t page)
{
    const OlSettingsHotkeysPage* p = find_page(page);
    return p ? p->title : 0;
}

/* The display is exact; keep the old percent key for existing config files. */
static const MenuItem kScaleConfig = {
    .type = 3, .flags = 2, .label = "Menu scale (%)", .value = &g_menuScale,
    .min = 80, .max = 150, .step = 5,
};

unsigned settings_hotkeys_collect(const MenuPage* pages, unsigned count,
                                 const MenuItem** out, unsigned max)
{
    unsigned n = settings_collect(pages, count, out, max);
    for (unsigned p = 0; p < sizeof kSettingsHotkeysPages / sizeof *kSettingsHotkeysPages; ++p) {
        const MenuPage* menu = &kSettingsHotkeysPages[p].menu;
        for (uint64_t r = 0; r < menu->count; ++r) {
            const MenuItem* item = &menu->items[r];
            if (!item->value) continue;
            if (item->value == &g_menuScale) item = &kScaleConfig;
            /* Search the input tables, not only out[], so a short buffer
             * still reports the right required count. */
            unsigned slot = 0;
            bool replaced = false;
            for (unsigned q = 0; q < count && !replaced; ++q) {
                if (!pages[q].items) continue;
                for (uint64_t j = 0; j < pages[q].count; ++j) {
                    const MenuItem* old = &pages[q].items[j];
                    if (old->type < 2 || old->type > 4 || !old->value || !old->label) continue;
                    if (old->value == item->value) {
                        if (slot < max) out[slot] = item;
                        replaced = true;
                        break;
                    }
                    ++slot;
                }
            }
            if (!replaced) {
                if (n < max) out[n] = item;
                ++n;
            }
        }
    }
    return n;
}

bool settings_hotkeys_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    if (page != OL_SETTINGS_LAYOUT_PAGE || action != 48 || arg != 0) return false;
    g_menuScale = 115;
    g_olMenuWidth = 700;
    g_maxVisible = 19;
    g_menuAnchor = g_menuOffX = g_menuOffY = 0;
    g_olHeaderHeight = 150;
    g_olRowHeight = 56;
    g_olCornerRadius = 16;
    g_olHeaderImages = g_olLinkText = g_olFooter = g_showScrollbar = 1;
    g_olRowIcons = g_olVersionText = g_olBlur = g_olAnimations = 1;
    return true;
}

int settings_hotkeys_visible(void)
{
    return g_maxVisible > 18 ? 18 : (g_maxVisible < 6 ? 6 : g_maxVisible);
}
OlLayoutTransform settings_hotkeys_transform(void)
{
    const int width = (g_olMenuWidth * g_menuScale + 50) / 100;
    const double sx = width / 805.0, sy = g_menuScale / 100.0;
    const int left = g_menuAnchor == OL_LAYOUT_ANCHOR_LEFT ? 231 :
                     g_menuAnchor == OL_LAYOUT_ANCHOR_CENTRE ? (3840 - width) / 2 : 3609 - width;
    return (OlLayoutTransform){left + (double)g_menuOffX - 2804.0 * sx,
                              367.0 + g_menuOffY - 367.0 * sy, sx, sy};
}

double settings_hotkeys_strip_y(void) { return 367.0 + g_olHeaderHeight; }
double settings_hotkeys_body_y(void) { return settings_hotkeys_strip_y() + 64.0; }
double settings_hotkeys_row_y(int row) { return settings_hotkeys_body_y() + row * (double)g_olRowHeight; }
OlMenuGeometry settings_hotkeys_geometry(int rows)
{
    int limit = settings_hotkeys_visible();
    int shown = rows < limit ? rows : limit;
    double height = shown * (double)g_olRowHeight, footer = settings_hotkeys_body_y() + height;
    return (OlMenuGeometry){height, footer, footer + 37.5};
}

enum { HK_FIRST, HK_BOOST, HK_NOCLIP, HK_GOD, HK_WAYPOINT };
enum { HK_COUNT = 5, HK_R3 = 4 };
static uint32_t previous, pending;

uint32_t settings_hotkeys_pad(uint32_t buttons, bool blocked)
{
    /* v0.6 0x48baf..0x48c40 and u16 table at vaddr 0x116930. The edge
     * is on the complete chord: either key can be pressed first. */
    static const uint16_t masks[] = {16, 64, 128, 32, 32768, 4096, 8192, 16384, 1024, 2048};
    const uint32_t old = previous;
    previous = buttons;
    if (blocked || g_olHotkeysOff || !(buttons & HK_R3)) return 0;
    /* God/waypoint: v0.6 .data defaults at 0x11a10c and 0x11a110.
     * Their action rows already exist and are not duplicated on this page. */
    const int32_t bindings[HK_COUNT] = {g_olHotkeyFirstPerson, g_olHotkeyBoost, g_olHotkeyNoClip, 1, 4};
    uint32_t fired = 0, consumed = 0;
    for (unsigned i = 0; i < HK_COUNT; ++i) {
        unsigned choice = (unsigned)bindings[i];
        if (choice >= sizeof masks / sizeof *masks) continue;
        uint32_t mask = masks[choice];
        if (!(buttons & mask)) continue;
        consumed |= mask; /* v0.6 0x48c0f, 0x48fdc..0x48fe6 */
        if ((old & (HK_R3 | mask)) != (HK_R3 | mask)) fired |= UINT32_C(1) << i;
    }
    if (fired) {
        /* Two toggle presses before a script tick cancel; one-shot requests
         * coalesce, just like the original pending boost/teleport words. */
        const uint32_t toggles = (1u << HK_FIRST) | (1u << HK_NOCLIP) | (1u << HK_GOD);
        uint32_t before = __atomic_load_n(&pending, __ATOMIC_RELAXED);
        while (!__atomic_compare_exchange_n(&pending, &before,
                                             (before ^ (fired & toggles)) | (fired & ~toggles),
                                             false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
    }
    return consumed;
}

static int boost(void)
{
    FxEntity ped;
    uint64_t vehicle[4] = {0}, out[4] = {0};
    if (!fx_player(&ped)) return 0;
    /* Existing vehsub path: v0.6 .text 0x15500 / shapes 0x6aeeb50,
     * tsv 5942. Unlike includeLast=1 there, require the current vehicle. */
    const uint64_t who[] = {ped.slot[0], ped.slot[1], 0};
    fx_native(0x6eeeb50, who, 3, vehicle);
    if (!(vehicle[0] | vehicle[1])) return 0;
    /* FUN_0016ca09 / vaddr 0x6ca83 reads entity+0x50..0x58.
     * tsv 4223, eboot 0x6f673a3..0x6f673e5: this native reads exactly
     * that vector, Entity (two slots) -> Vector3. */
    fx_native(0x6f67370, vehicle, 2, out);
    const FxVec3 f = fx_vec3(out);
    if (f.x == 0.0f && f.y == 0.0f && f.z == 0.0f) return 0;
    /* FUN_0016ca09 @ 0x6ca6f: GET_ENTITY_SPEED_VECTOR (Entity, 0), 3 slots.
     * @ 0x6cab7 SET_ENTITY_VELOCITY (Entity, Vector3), 4 slots.
     * @ 0x15e6c, constant at 0xd360c = 15.0 m/s added along forward. */
    const uint64_t speed[] = {vehicle[0], vehicle[1], 0};
    fx_native(0x6f64340, speed, 3, out);
    const FxVec3 v = fx_vec3(out);
    const uint64_t args[] = {vehicle[0], vehicle[1], fx_xy(v.x + 15.0f * f.x, v.y + 15.0f * f.y),
                            fx_float(v.z + 15.0f * f.z)};
    fx_native(0x6f61490, args, 4, 0);
    return 1;
}

int settings_hotkeys_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (page != OL_SETTINGS_HOTKEYS_PAGE || action != 0) return 0;
    /* v0.6 table 0xd3070 and stores at 0x48c7b..0x48c84 / 0x48d1c..0x48d26. */
    switch (arg) {
    case HK_FIRST: g_selfFirstPerson ^= 1; break; /* 0x153634: Self, not VI-Patches */
    case HK_BOOST: return boost(); /* pending 0x156f00=1, consumed at 0x15e63 */
    case HK_NOCLIP: g_selfNoClip ^= 1; break; /* 0x13d640 */
    case HK_GOD: g_selfGod ^= 1; break; /* 0x14e9e0 */
    case HK_WAYPOINT: /* pending 0x1287dc=11, same arg as Open Teleport > Waypoint */
        if (g_tpReq) return 0; /* Do not overwrite another teleport. */
        g_tpReq = 11;
        return 1;
    default: return 0;
    }
    ++g_valRev;
    return 1;
}

void settings_hotkeys_effects_tick(void)
{
    uint32_t events = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (g_olHotkeysOff) return;
    for (unsigned i = 0; i < HK_COUNT; ++i)
        if (events & (UINT32_C(1) << i)) (void)settings_hotkeys_effects_action(OL_SETTINGS_HOTKEYS_PAGE, 0, (int32_t)i);
}

void settings_hotkeys_menu_tick(void) { settings_hotkeys_effects_tick(); }
