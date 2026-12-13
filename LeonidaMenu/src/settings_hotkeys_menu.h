#ifndef OL_SETTINGS_HOTKEYS_MENU_H
#define OL_SETTINGS_HOTKEYS_MENU_H
#include "types.h"
#include "layout_anchor.h"
#include "menu_geometry.h"

#define OL_SETTINGS_LAYOUT_PAGE 171 /* v0.6 p60 */
#define OL_SETTINGS_HOTKEYS_PAGE 172 /* v0.6 p61 */

typedef struct {
    int32_t page;
    const char* title;
    MenuPage menu;
} OlSettingsHotkeysPage;
extern const OlSettingsHotkeysPage kSettingsHotkeysPages[2];
extern const MenuItem kSettingsHotkeysLinks[2];

extern int32_t g_olMenuWidth, g_olHeaderHeight, g_olRowHeight, g_olCornerRadius;
extern int32_t g_olHeaderImages, g_olLinkText, g_olFooter, g_olRowIcons;
extern int32_t g_olVersionText, g_olBlur, g_olAnimations;
extern int32_t g_olHotkeysOff, g_olHotkeyFirstPerson, g_olHotkeyBoost, g_olHotkeyNoClip;

int settings_hotkeys_menu_page(int32_t page);
int32_t settings_hotkeys_menu_count(int32_t page);
int settings_hotkeys_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* settings_hotkeys_menu_title(int32_t page);
bool settings_hotkeys_menu_action(int32_t page, uint8_t action, int32_t arg);
void settings_hotkeys_menu_tick(void);

/* Called for every valid sample, including when input is blocked. Returns the
 * assigned button bits to remove from the physical pad word, not R3 itself. */
uint32_t settings_hotkeys_pad(uint32_t buttons, bool blocked);
int settings_hotkeys_effects_action(int32_t page, uint8_t action, int32_t arg);
void settings_hotkeys_effects_tick(void);

/* Extends the existing collector: replace existing Layout descriptors by
 * pointer, then append new settings. No duplicate storage or duplicate keys. */
unsigned settings_hotkeys_collect(const MenuPage* pages, unsigned count,
                                 const MenuItem** out, unsigned max);

/* OpenLeonida has 18 authored text/icon slots. The v0.6 record retains max=19. */
int settings_hotkeys_visible(void);
OlLayoutTransform settings_hotkeys_transform(void);
double settings_hotkeys_strip_y(void);
double settings_hotkeys_body_y(void);
double settings_hotkeys_row_y(int row);
OlMenuGeometry settings_hotkeys_geometry(int rows);
#endif
