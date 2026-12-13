/* Drives the real Vehicle subpage module: prints every row of the five pages and asserts the invariants the
 * shared menu code relies on (row shape per type, unique value slots inside the module, subpage targets). The
 * Python test compares the printout with the v0.6 row dump. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "vehsub_menu.h"
#include "vehsub_game.h"
#include "tables.h"

/* Stand-ins for the open menu's globals the tables and the effects bind to. */
int32_t g_vsInside = 1, g_vsReplace = 1, g_frame, g_rgbR = 255, g_rgbG, g_rgbB, g_rgbReq, g_rgbZone, g_vsIdx = -1;
uintptr_t g_vsReq;
/* vehsub_effects.c reads the vehicle table for Clone last car; the probe never gets that far. */
const VehicleRow kVeh[327];

/* Game seam stubs: the menu test never reaches the game, so these only have to exist. */
uintptr_t vehsub_game_vehicle_object(FxEntity veh) { (void)veh; return 0; }
uintptr_t vehsub_game_vehicle_data(uintptr_t object) { (void)object; return 0; }
int32_t vehsub_game_category_token(uintptr_t data, uint32_t category) { (void)data; (void)category; return 0; }
uint64_t vehsub_game_vehicle_model(uintptr_t object) { (void)object; return 0; }
int vehsub_game_vehicle_is_aircraft(uintptr_t object) { (void)object; return 0; }
int vehsub_game_vehicle_class(uintptr_t object) { (void)object; return -1; }

static const uint8_t kVehsubIds[] = {OL_VEHSUB_PAINT_PAGE, OL_VEHSUB_EXTRAS_PAGE, OL_VEHSUB_SPAWN_OPTIONS_PAGE,
                                 OL_VEHSUB_STANCE_PAGE, OL_VEHSUB_FUNNY_PAGE};
static const uint8_t kExternalPages[] = {40, 41}; /* the open Customize and Paint list pages */

static int32_t* values[128];
static unsigned value_count;

/* Every editable row of this module gets its own global: no two rows may share a value slot, or the pad handler
 * would move two settings at once. The two Spawn option rows that are the open Vehicle Menu's own settings
 * (g_vsInside, g_vsReplace) are the deliberate exception and are checked separately. */
static void claim_value(MenuItem* item)
{
	assert(item->value);
	for (unsigned i = 0; i < value_count; ++i) assert(values[i] != item->value);
	assert(value_count < 128);
	values[value_count++] = item->value;
}

static int external_page(int page)
{
	for (unsigned i = 0; i < sizeof kExternalPages; ++i)
		if (kExternalPages[i] == page) return 1;
	return 0;
}

static void check_row(MenuItem* item)
{
	assert(item->label && item->label[0]);
	switch (item->type) {
	case 0: /* command: the action carries the meaning, arg may be sparse */
		assert(item->action);
		break;
	case 1: /* subpage: a page of this module, or one of the open menu's list pages with the v0.6 argument */
		assert(!item->action);
		assert(vehsub_menu_page(item->page) || external_page(item->page));
		if (vehsub_menu_page(item->page)) {
			assert(!item->arg);
			assert(vehsub_menu_count(item->page) > 0);
		}
		break;
	case 2: /* toggle on its own global */
		assert(!item->action && !item->arg && !item->names && !item->text);
		assert(!item->min && !item->max && !item->step && !item->flags);
		claim_value(item);
		break;
	case 3: /* slider: ordered range, positive step, default inside the range */
		assert(!item->action && !item->arg && !item->names && !item->text);
		assert(item->min < item->max && item->step > 0);
		assert(*item->value >= item->min && *item->value <= item->max);
		assert((*item->value - item->min) % item->step == 0);
		claim_value(item);
		break;
	case 4: /* choice list: names[0..max] exist, max+1 is the terminator slot; an action runs on X as well */
		assert(!item->text && item->names && !item->flags);
		assert(item->min == 0 && item->max > 0);
		assert(*item->value >= 0 && *item->value <= item->max);
		claim_value(item);
		for (int i = 0; i <= item->max; ++i) assert(item->names[i] && item->names[i][0]);
		assert(!item->names[item->max + 1]);
		break;
	case 6: /* header: label only */
		assert(!item->action && !item->arg && !item->page && !item->value && !item->names && !item->text);
		break;
	default: assert(0);
	}
}

static void rows_and_shape(void)
{
	printf("pages=%zu\n", sizeof kVehsubIds / sizeof kVehsubIds[0]);
	for (unsigned p = 0; p < sizeof kVehsubIds / sizeof kVehsubIds[0]; ++p) {
		int page = kVehsubIds[p];
		int32_t count = vehsub_menu_count(page);
		const char* title = vehsub_menu_title(page);
		assert(count > 0 && title && title[0]);
		printf("P|%d|%s|%d\n", page, title, count);
		for (int i = 0; i < count; ++i) {
			MenuItem item;
			char label[256] = {0};
			assert(vehsub_menu_item(page, i, &item, label));
			check_row(&item);
			printf("R|%d|%d|%u|%u|%d|%s", page, i, item.type, item.action, item.arg, item.label);
			if (item.type == 1) printf("|page=%u", item.page);
			if (item.type == 3) printf("|min=%d|max=%d|step=%d|decimals=%u|default=%d", item.min, item.max, item.step, item.flags, *item.value);
			if (item.type == 4)
				for (int n = 0; n <= item.max; ++n) printf("|%s", item.names[n]);
			if (item.type == 2) printf("|default=%d", *item.value);
			printf("\n");
		}
		/* One past the end and negative rows are refused without writing the row. */
		MenuItem item = {.label = "untouched"};
		char label[8] = "keep";
		assert(!vehsub_menu_item(page, count, &item, label));
		assert(!vehsub_menu_item(page, -1, &item, label));
		assert(!strcmp(item.label, "untouched") && !strcmp(label, "keep"));
	}
	/* Every page id is above the generated kVehsubIds table and inside the assigned block. */
	assert(kVehsubIds[0] == 130 && kVehsubIds[sizeof kVehsubIds / sizeof kVehsubIds[0] - 1] == 134);
	assert(!vehsub_menu_page(129) && !vehsub_menu_page(135));
	assert(vehsub_menu_count(135) == 0 && !vehsub_menu_item(135, 0, &(MenuItem){0}, (char[8]){0}));
}

static void actions(void)
{
	/* Performed here: Reset to stock and Clone last car. Refused (0): everything else, including the open
	 * menu's own action 26 and a foreign page id. */
	assert(!vehsub_menu_action(133, 30, 0));
	assert(vehsub_menu_action(133, 30, 1));
	assert(vehsub_menu_action(131, 58, 533));
	assert(!vehsub_menu_action(131, 58, 514));
	assert(!vehsub_menu_action(131, 58, 516));
	assert(!vehsub_menu_action(131, 58, 534));
	assert(!vehsub_menu_action(131, 58, 513));
	assert(!vehsub_menu_action(132, 26, 0));
	assert(!vehsub_menu_action(37, 30, 1));
	/* Reset to stock zeroed the Stance state. */
	assert(!g_vehsubRideHeight && !g_vehsubWheelWidthRear && !g_vehsubTailTint && !g_vehsubHeadTint);
	vehsub_menu_tick(); /* on foot: nothing to apply, must not touch the stubs */
}

int main(void)
{
	rows_and_shape();
	actions();
	printf("state OK\n");
	return 0;
}
