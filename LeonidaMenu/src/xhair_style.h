#ifndef LEONIDA_XHAIR_STYLE_H
#define LEONIDA_XHAIR_STYLE_H
/* Weapon Menu (v0.6 p46) > Crosshair > "Crosshair style", game side. See xhair_style.c for the evidence.
 * The row itself is tables/menu_weapon.c (choice 0..10, value word g_weapon.crosshairStyle). */
#include <stdint.h>

/* Once per script tick, menu open or closed. frame is the caller's frame counter (g_scriptFrame on the
 * console); v0.6 reads its own frame word 0x11a348 at .text 0x20c0b. */
void xhair_style_tick(uint32_t frame);

/* v0.6 FUN_0019f081 (.text 0x9f081) through FUN_00168501 (.text 0x68501): the HUD entry of a held-weapon
 * hash. 0 for hash 0, for a hash outside the v0.6 weapon list, for a list key of 0, for a record the game
 * does not have, and for an entry whose +0x08 is not the list key. */
uintptr_t xhair_style_widget(uint32_t weapon);

/* v0.6 .rodata 0x1024e0: the style hash per row choice. Index 0 ("Game") is 0. */
#define XHAIR_STYLE_COUNT 11u
#define XHAIR_STYLE_GAME 0u
#define XHAIR_STYLE_NONE 1u
extern const uint32_t kXhairStyleHash[XHAIR_STYLE_COUNT];

#ifdef XHAIR_STYLE_TEST
/* Host tests only: forget an owned entry, as a fresh load of the menu would. */
void xhair_style_test_reset(void);
#endif

#endif
