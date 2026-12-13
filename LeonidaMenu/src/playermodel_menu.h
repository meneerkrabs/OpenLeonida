#ifndef LEONIDA_PLAYERMODEL_MENU_H
#define LEONIDA_PLAYERMODEL_MENU_H

#include "types.h"

/* Player Model Menu: the Leonida v0.6 rows that the open menu did not have yet, in their
 * original row order, types and action/argument pairs. The rows themselves live in
 * tables/menu_playermodel.c; this module is the page registry the shared menu code asks for
 * counts, rows, titles and actions.
 *
 * What already existed is NOT repeated here (see INTEGRATION.md):
 *   v0.6 p19 "Model Changer"      -> open page 17 (kPlayer row 0)
 *   v0.6 p19 "Outfit Changer"     -> open page 22 (kPlayer row 1)
 *   v0.6 p19 "Model favorites (XML)" -> open page 50 (kPlayer row 3)
 *   v0.6 p245 "Saved outfits (XML)"  -> open page COMMUNITY_OUTFIT_MENU_PAGE (Outfit Changer row 13)
 *   v0.6 p20  "Ready outfits"        -> open page 20 (Outfit Changer row 0)
 *
 * Page ids: the coordination block 136..142 is assigned to this area. Page 19 itself stays
 * the generated kPlayer table; it only needs one link row to OL_PM_OPTIONS_PAGE.
 *
 * These pages are dynamic like the Self pages: page_items(), get_item() and tick_title() must
 * ask this module before they touch kPages[page] (see self_menu.h for the get_item() mask). */
#define OL_PM_OPTIONS_PAGE 136   /* v0.6 p19  Player Model Menu, the rows kPlayer lacks */
#define OL_PM_PRESETS_PAGE 137   /* v0.6 p62  Outfit presets */
#define OL_PM_SOFTSWAP_PAGE 138  /* v0.6 p213 Soft swap (the story keeps working) */
#define OL_PM_JASON_PAGE 139     /* v0.6 p196 Jason */
#define OL_PM_LUCIA_PAGE 140     /* v0.6 p197 Lucia */

/* One entry per Player Model page, in menu order. */
typedef struct PmPageRow {
	uint8_t page;
	uint8_t count;
	const char* title;
	const MenuItem* items;
} PmPageRow;

extern const PmPageRow kPlayerModelPages[5];

/* The row tables themselves (tables/menu_playermodel.c); kPlayerModelPages already points at them. */
extern const MenuItem kPmOptions[20];
extern const MenuItem kPmPresets[18];
extern const MenuItem kPmSoftSwap[9];
extern const MenuItem kPmJason[2];
extern const MenuItem kPmLucia[2];

int playermodel_menu_page(int32_t page);  /* 1 when the id belongs to this module */
int32_t playermodel_menu_count(int32_t page);
int playermodel_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* playermodel_menu_title(int32_t page);
/* Claims a v0.6 action when the given page carries exactly that (action, arg) pair; the
 * request is published in g_pmPage/g_pmAction/g_pmArg for the effect layer. Returns false
 * for every other pair so the caller can keep its own handling (Self uses 50/2 too). */
bool playermodel_menu_action(int32_t page, uint8_t action, int32_t arg);
/* Refreshes the read-only texts (slot description). Does not touch the pending request. */
void playermodel_menu_tick(void);

/* The latest claimed request, consumed by playermodel_effects_action(). */
extern int32_t g_pmPage;   /* page the row was on */
extern int32_t g_pmAction; /* v0.6 action id */
extern int32_t g_pmArg;    /* its argument */
extern uint32_t g_pmReq;   /* count of claimed requests */

/* Toggles, slider and choice of these pages: the shared pad handler writes these directly
 * through MenuItem.value. Defaults are the v0.6 ELF initial values. */
extern int32_t g_pmSlot;           /* Slot slider, 1..20, default 1 (.data 0x1186a8) */
extern int32_t g_pmLockOutfit;     /* Lock outfit (.bss 0x139b20) */
extern int32_t g_pmKeepLook;       /* Keep look, allow accessories (.bss 0x13bf88) */
extern int32_t g_pmRandomEvery;    /* Random outfit every: 0 Off, 1 5 s, 2 10 s, 3 30 s (.bss 0x182374) */
extern int32_t g_pmKeepWeapons;    /* Keep weapons on model change (.bss 0x1397b4) */
extern int32_t g_pmAnimalAttack;   /* Animal attack (R2), default 1 (.data 0x11928c) */
extern int32_t g_pmLuciaAnims;     /* Use Lucia's animations (.bss 0x1363e0) */
extern int32_t g_pmJasonAnims;     /* Use Jason's animations (.bss 0x1363e4) */
extern int32_t g_pmLuciaPlays;     /* Lucia plays as this model (.bss 0x136528) */
extern int32_t g_pmJasonPlays;     /* Jason plays as this model (.bss 0x13652c) */
extern int32_t g_pmKeepWalkVoice;  /* Keep the model's walk & voice (.bss 0x1399b4) */

/* Read-only texts of the info rows (v0.6 keeps them in .bss and fills them at run time). */
#define PM_TEXT_CAP 96
extern char g_pmSlotText[PM_TEXT_CAP];       /* "In this slot": "empty" or the saved slot's contents */
extern char g_pmPresetsFileText[PM_TEXT_CAP]; /* "Presets file": "saved" / "write error" after a save, empty before */

#endif
