#ifndef LEONIDA_VEHSUB_MENU_H
#define LEONIDA_VEHSUB_MENU_H

#include "types.h"

/* Vehicle Menu subpages: Leonida v0.6 pages 42 (Paint), 81 (Extras), 90 (Spawn Options Menu), 110 (Stance &
 * wheels) and 177 (Funny car) in their original row order, types and action/argument pairs. The rows live in
 * tables/menu_vehsub.c; this module is the page registry the shared menu code asks for counts, rows and titles,
 * and the place where their commands are turned into effects (vehsub_effects.c).
 *
 * Page ids: the coordination block 130..135 holds these five pages (135 is spare). Every id is above the 59
 * generated kPages entries, so nothing here shadows a v0.6 page number that the port already uses.
 *
 * The v0.6 Vehicle Menu root (p37) links them as: Paint -> p42, Spawn Options Menu -> p90, Stance & wheels ->
 * p110, Extras -> p81, Funny car -> p177. The root page itself is not part of this module.
 *
 * These pages are dynamic, like the Self pages: page_items(), get_item() and tick_title() must ask this module
 * before they touch kPages[page] (see INTEGRATION.md for the exact hook lines). */
#define OL_VEHSUB_PAINT_PAGE 130        /* v0.6 p42  Paint */
#define OL_VEHSUB_EXTRAS_PAGE 131       /* v0.6 p81  Extras */
#define OL_VEHSUB_SPAWN_OPTIONS_PAGE 132 /* v0.6 p90 Spawn Options Menu */
#define OL_VEHSUB_STANCE_PAGE 133       /* v0.6 p110 Stance & wheels */
#define OL_VEHSUB_FUNNY_PAGE 134        /* v0.6 p177 Funny car */

/* One entry per page, in menu order. */
typedef struct VehsubPageRow {
	uint8_t page;
	uint8_t count;
	const char* title;
	const MenuItem* items;
} VehsubPageRow;

extern const VehsubPageRow kVehsubPages[5];

/* The row tables themselves (tables/menu_vehsub.c); kVehsubPages already points at them. */
extern const MenuItem kVehsubPaint[11];
extern const MenuItem kVehsubExtras[27];
extern const MenuItem kVehsubSpawnOptions[6];
extern const MenuItem kVehsubStance[25];
extern const MenuItem kVehsubFunny[3];

int vehsub_menu_page(int32_t page);  /* 1 when the id belongs to this module */
int32_t vehsub_menu_count(int32_t page);
int vehsub_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* vehsub_menu_title(int32_t page);
/* Runs a command of these pages (X on a type-0 row, or on a type-4 row with an action). Returns 1 when the
 * command was performed here, 0 when the caller must keep its own handling (action 26 "Delete last spawned" is
 * the open menu's own case, for example). */
bool vehsub_menu_action(int32_t page, uint8_t action, int32_t arg);
void vehsub_menu_tick(void); /* once per script tick: applies the toggles, sliders and choices */

/* Toggles, sliders and choice lists of the five pages: the shared pad handler writes these directly through
 * MenuItem.value. The v0.6 defaults (menu image .data) are kept: Colour 20, Rainbow speed 3, Height 50. */
extern int32_t g_vehsubColour;
extern int32_t g_vehsubFinish;
extern int32_t g_vehsubRainbow;
extern int32_t g_vehsubRainbowSpeed;
extern int32_t g_vehsubFreeze;
extern int32_t g_vehsubFire;
extern int32_t g_vehsubEngineOn;
extern int32_t g_vehsubDrift;
extern int32_t g_vehsubInstantStop;
extern int32_t g_vehsubCarWeapons;
extern int32_t g_vehsubHydraulics;
extern int32_t g_vehsubCollisionBomb;
extern int32_t g_vehsubTrick;
extern int32_t g_vehsubSpeedLimiter;
extern int32_t g_vehsubAutoDrive;
extern int32_t g_vehsubStunt;
extern int32_t g_vehsubSpin;
extern int32_t g_vehsubIndicators;
extern int32_t g_vehsubSiren;
extern int32_t g_vehsubMuteSiren;
extern int32_t g_vehsubSeeThrough;
extern int32_t g_vehsubCarry;
extern int32_t g_vehsubAircraftAir;
extern int32_t g_vehsubRandomStyle;
extern int32_t g_vehsubSpawnCustom;
extern int32_t g_vehsubRideHeight;
extern int32_t g_vehsubRideHeightFront;
extern int32_t g_vehsubRideHeightRear;
extern int32_t g_vehsubCamber;
extern int32_t g_vehsubCamberFront;
extern int32_t g_vehsubCamberRear;
extern int32_t g_vehsubTrackWidth;
extern int32_t g_vehsubTrackWidthFront;
extern int32_t g_vehsubTrackWidthRear;
extern int32_t g_vehsubRimSize;
extern int32_t g_vehsubRimSizeFront;
extern int32_t g_vehsubRimSizeRear;
extern int32_t g_vehsubWheelSize;
extern int32_t g_vehsubWheelSizeFront;
extern int32_t g_vehsubWheelSizeRear;
extern int32_t g_vehsubWheelWidth;
extern int32_t g_vehsubWheelWidthFront;
extern int32_t g_vehsubWheelWidthRear;
extern int32_t g_vehsubTailTint;
extern int32_t g_vehsubHeadTint;
extern int32_t g_vehsubDisguise;
extern int32_t g_vehsubHeight;
extern int32_t g_vehsubDisguiseOn;

#endif
