#include "settings_hotkeys_menu.h"
#include "globals.h"

static const char* const kAnchors[] = {"Right", "Centre", "Left"};
static const char* const kEnabled[] = {"On", "Off"};
static const char* const kButtons[] = {
    "R3 + Up", "R3 + Down", "R3 + Left", "R3 + Right", "R3 + Square",
    "R3 + Triangle", "R3 + Circle", "R3 + Cross", "R3 + L1", "R3 + R1", "Off",
};

#define SLIDE(text, val, low, high, stride, decimals) \
    {.type = 3, .flags = decimals, .label = text, .value = &val, .min = low, .max = high, .step = stride}
#define CHOICE(text, val, list) \
    {.type = 4, .label = text, .value = &val, .max = sizeof(list) / sizeof(*list) - 1, .names = list}
#define TOGGLE(text, val) {.type = 2, .label = text, .value = &val}
#define TABLE(name) __attribute__((section(".table." #name), used))

/* ELF PT_LOAD vaddr 0xc5160..0xc5660, value slots in the external LAY2 block.
 * The five old layout values are reused, not duplicated. Source headings
 * (status kop) are omitted by the scope filter. */
static const MenuItem kOlSettingsLayout[] TABLE(kOlSettingsLayout) = {
    SLIDE("Menu scale", g_menuScale, 80, 150, 5, 2),
    SLIDE("Menu width", g_olMenuWidth, 560, 1000, 20, 0),
    SLIDE("Max visible options", g_maxVisible, 6, 19, 1, 0),
    SLIDE("Header height", g_olHeaderHeight, 100, 220, 10, 0),
    SLIDE("Row height", g_olRowHeight, 44, 80, 2, 0),
    SLIDE("Corner radius", g_olCornerRadius, 0, 40, 2, 0),
    CHOICE("Anchor", g_menuAnchor, kAnchors),
    SLIDE("Horizontal offset", g_menuOffX, -1600, 1600, 20, 0),
    SLIDE("Vertical offset", g_menuOffY, -260, 1200, 10, 0),
    TOGGLE("Header images", g_olHeaderImages),
    TOGGLE("Link text", g_olLinkText),
    TOGGLE("Footer", g_olFooter),
    TOGGLE("Scrollbar", g_showScrollbar),
    TOGGLE("Row icons", g_olRowIcons),
    TOGGLE("Version text", g_olVersionText),
    TOGGLE("Blur", g_olBlur),
    TOGGLE("Animations", g_olAnimations),
    {.type = 0, .action = 48, .label = "Reset layout"},
};

/* ELF vaddr 0xc5710..0xc5810. The final two source choices are not duplicated:
 * God mode and Teleport to waypoint use the original default chord. */
static const MenuItem kOlSettingsHotkeys[] TABLE(kOlSettingsHotkeys) = {
    CHOICE("Hotkeys (R3 + button)", g_olHotkeysOff, kEnabled),
    CHOICE("First person", g_olHotkeyFirstPerson, kButtons),
    CHOICE("Vehicle boost", g_olHotkeyBoost, kButtons),
    CHOICE("No clip", g_olHotkeyNoClip, kButtons),
};

const MenuItem kSettingsHotkeysLinks[2] TABLE(kSettingsHotkeysLinks) = {
    {.type = 1, .page = OL_SETTINGS_LAYOUT_PAGE, .label = "Layout"},
    {.type = 1, .page = OL_SETTINGS_HOTKEYS_PAGE, .label = "Hotkeys"},
};

const OlSettingsHotkeysPage kSettingsHotkeysPages[2] TABLE(kSettingsHotkeysPages) = {
    {OL_SETTINGS_LAYOUT_PAGE, "Layout", {kOlSettingsLayout, sizeof kOlSettingsLayout / sizeof *kOlSettingsLayout}},
    {OL_SETTINGS_HOTKEYS_PAGE, "Hotkeys", {kOlSettingsHotkeys, sizeof kOlSettingsHotkeys / sizeof *kOlSettingsHotkeys}},
};
