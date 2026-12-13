/* Vehicle Menu subpages (v0.6 p42, p81, p90, p110, p177): the page registry the shared menu code asks for counts,
 * rows and titles, the state globals behind the toggles/sliders/choices, and the two entry points of the effects
 * layer (vehsub_effects.c): the command handler and the per-tick call.
 *
 * The rows live in tables/menu_vehsub.c. Like the Self pages these pages are dynamic: they must be answered before
 * kPages[page] is touched (see self_menu.h for why the get_item() mask makes that mandatory; INTEGRATION.md has
 * the hook lines). */
#include "vehsub_menu.h"
#include "vehsub_effects.h"

int32_t g_vehsubColour = 20; /* v0.6 default (.data) */
int32_t g_vehsubFinish;
int32_t g_vehsubRainbow;
int32_t g_vehsubRainbowSpeed = 3; /* v0.6 default (.data) */
int32_t g_vehsubFreeze;
int32_t g_vehsubFire;
int32_t g_vehsubEngineOn;
int32_t g_vehsubDrift;
int32_t g_vehsubInstantStop;
int32_t g_vehsubCarWeapons;
int32_t g_vehsubHydraulics;
int32_t g_vehsubCollisionBomb;
int32_t g_vehsubTrick;
int32_t g_vehsubSpeedLimiter;
int32_t g_vehsubAutoDrive;
int32_t g_vehsubStunt;
int32_t g_vehsubSpin;
int32_t g_vehsubIndicators;
int32_t g_vehsubSiren;
int32_t g_vehsubMuteSiren;
int32_t g_vehsubSeeThrough;
int32_t g_vehsubCarry;
int32_t g_vehsubAircraftAir;
int32_t g_vehsubRandomStyle;
int32_t g_vehsubSpawnCustom;
int32_t g_vehsubRideHeight;
int32_t g_vehsubRideHeightFront;
int32_t g_vehsubRideHeightRear;
int32_t g_vehsubCamber;
int32_t g_vehsubCamberFront;
int32_t g_vehsubCamberRear;
int32_t g_vehsubTrackWidth;
int32_t g_vehsubTrackWidthFront;
int32_t g_vehsubTrackWidthRear;
int32_t g_vehsubRimSize;
int32_t g_vehsubRimSizeFront;
int32_t g_vehsubRimSizeRear;
int32_t g_vehsubWheelSize;
int32_t g_vehsubWheelSizeFront;
int32_t g_vehsubWheelSizeRear;
int32_t g_vehsubWheelWidth;
int32_t g_vehsubWheelWidthFront;
int32_t g_vehsubWheelWidthRear;
int32_t g_vehsubTailTint;
int32_t g_vehsubHeadTint;
int32_t g_vehsubDisguise;
int32_t g_vehsubHeight = 50; /* v0.6 default (.data): 0.50 m with two decimals */
int32_t g_vehsubDisguiseOn;

static const VehsubPageRow* vehsub_page(int32_t page)
{
	for (unsigned i = 0; i < sizeof kVehsubPages / sizeof kVehsubPages[0]; ++i)
		if (kVehsubPages[i].page == page) return &kVehsubPages[i];
	return 0;
}

int vehsub_menu_page(int32_t page)
{
	return vehsub_page(page) != 0;
}

int32_t vehsub_menu_count(int32_t page)
{
	const VehsubPageRow* p = vehsub_page(page);
	return p ? p->count : 0;
}

int vehsub_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
	const VehsubPageRow* p = vehsub_page(page);
	(void)label; /* every row of these pages carries a static label */
	if (!p || row < 0 || row >= p->count) return 0;
	*item = p->items[row];
	return 1;
}

const char* vehsub_menu_title(int32_t page)
{
	const VehsubPageRow* p = vehsub_page(page);
	return p ? p->title : "Vehicle Menu";
}

/* The command rows of these pages. The effects layer claims what it performs (action 30 arg 1, action 58 arg 533,
 * sounds included) and refuses the rest, so the caller keeps its own handling: action 26 "Delete last spawned" is
 * pad.c's case 26, and the unsupported action-58 rows get the caller's refusal sound. */
bool vehsub_menu_action(int32_t page, uint8_t action, int32_t arg)
{
	if (!vehsub_page(page)) return false;
	return vehsub_effects_action(page, action, arg) != 0;
}

void vehsub_menu_tick(void)
{
	vehsub_effects_tick();
}
