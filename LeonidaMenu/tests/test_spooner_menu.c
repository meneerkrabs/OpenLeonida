/* Host test for the Object Spooner page module. Builds against the real table
 * and the real page interface; no game memory, no stubs. */
#include "spooner_menu.h"
#include "spooner_browser.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define MENU(name) spooner_menu_##name

typedef struct {
	int page, type, action, arg;
	const char* label;
} Expect;

/* v0.6 ordering, remapped to 73..78, plus the local test row. Expect.page is
 * the source page; the target is checked separately in test_links. */
static const Expect kExpect[] = {
    {73, 1, 0, 0, "Spawn Entity Into World"},
    {73, 1, 0, 0, "Manage Entity Database"},
    {73, 1, 0, 0, "Remove Entities"},
    {73, 1, 0, 0, "Extras"},
    {73, 1, 0, 0, "Settings"},
    {73, 1, 0, 0, "Saved maps (XML)"},
    {73, 1, 0, 0, "Saved vehicles (XML)"},
    {73, 1, 0, 0, "Towing"},
    {74, 6, 0, 0, "Objects"},
    {74, 1, 0, 0, "Favourite objects"},
    {74, 1, 0, 0, "All objects"},
    {74, 0, SPOONER_MENU_ACTION_TYPE_NAME, 32, "Type object name"},
    {74, 6, 0, 0, "Peds"},
    {74, 1, 0, 0, "Peds & animals"},
    {74, 0, SPOONER_MENU_ACTION_TYPE_NAME, 33, "Type ped / animal name"},
    {74, 6, 0, 0, "Vehicles"},
    {74, 1, 0, 0, "Spawn Vehicle"},
    {75, 0, SPOONER_MENU_ACTION_DELETE, 1, "Delete last object"},
    {75, 0, SPOONER_MENU_ACTION_DELETE, 2, "Delete all objects"},
    {75, 0, SPOONER_MENU_ACTION_DELETE, 5, "Delete spawned animals"},
    {75, 0, SPOONER_MENU_ACTION_MAP_ICONS, 12, "Remove leftover map icons (50 m)"},
    {75, 0, SPOONER_MENU_ACTION_DELETE, 13, "Delete everything spawned"},
    {76, 6, 0, 0, "Stash bag"},
    {76, 3, 0, 0, "Cash in bag"},
    {76, 0, SPOONER_MENU_ACTION_DROP_STASH, 3, "Drop stash bag"},
    {76, 6, 0, 0, "Animals"},
    {76, 4, 0, 0, "Animal"},
    {76, 0, SPOONER_MENU_ACTION_SPAWN_ANIMAL, 4, "Spawn animal"},
    {76, 2, 0, 0, "Raining animals"},
    {76, 3, 0, 0, "Rain max count"},
    {77, 2, 0, 0, "Freeze spawned objects"},
    {77, 2, 0, 0, "Show spawned on map"},
    {78, 0, SPOONER_MENU_ACTION_ATTACH_TRAILER, 4, "Attach nearest trailer"},
    {78, 0, SPOONER_MENU_ACTION_DETACH_TRAILER, 5, "Detach trailer"},
    {78, 1, 0, 22, "Spawn a trailer"},
    {78, 6, 0, 0, "Tow parts (Spooner objects)"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, 16, "Tow hook"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, 17, "Tow hook (large)"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, 18, "Tow hook (small)"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, 19, "Tow hook (extra small)"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, 20, "Airport tow bar 1"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, 21, "Airport tow bar 2"},
    {78, 0, SPOONER_MENU_ACTION_TOW_PART, SPOONER_TOW_TEST_MARKER, "Test: attach nearby prop"},
};

static MenuItem fetch(int page, int row)
{
	static char scratch[191]; /* get_item's smallest buffer */
	MenuItem item;
	memset(&item, 0, sizeof item);
	memset(scratch, 0xaa, sizeof scratch);
	assert(MENU(item)(page, row, &item, scratch));
	for (unsigned i = 0; i < sizeof scratch; ++i) assert((unsigned char)scratch[i] == 0xaa);
	return item;
}

/* pad.c's change(): type 2 flips the bit, type 3 steps and clamps, type 4 wraps. */
static void change(MenuItem* item, int direction)
{
	int32_t* value = item->value;
	int32_t result;
	if (item->type == 4) {
		result = (int32_t)((uint32_t)*value + (uint32_t)direction);
		if (result < 0)
			result = item->max;
		else if (result > item->max)
			result = 0;
	} else if (item->type == 3) {
		if ((direction < 0 && *value <= item->min) || (direction > 0 && *value >= item->max)) return;
		result = (int32_t)((uint32_t)*value + (uint32_t)item->step * (uint32_t)direction);
		if (result < item->min)
			result = item->min;
		else if (result >= item->max)
			result = item->max;
	} else if (item->type == 2)
		result = *value ^ 1;
	else
		return;
	*value = result;
}

static void test_rows(void)
{
	unsigned total = sizeof kExpect / sizeof kExpect[0];
	assert(total == 43);
	int cursor_per_page[6] = {0};
	unsigned per_page[6] = {0};
	for (unsigned i = 0; i < total; ++i) {
		const Expect* e = &kExpect[i];
		int index = cursor_per_page[e->page - SPOONER_MENU_PAGE_FIRST]++;
		MenuItem item = fetch(e->page, index);
		if (item.type != e->type || item.action != e->action || item.arg != e->arg ||
		    !item.label || strcmp(item.label, e->label)) {
			fprintf(stderr, "page %d row %d: type %d/%d action %d/%d arg %d/%d label \"%s\"/\"%s\"\n", e->page, index,
			        item.type, e->type, item.action, e->action, item.arg, e->arg, item.label, e->label);
			assert(0);
		}
		++per_page[e->page - SPOONER_MENU_PAGE_FIRST];
	}
	for (unsigned p = 0; p < 6; ++p)
		assert(MENU(count)(SPOONER_MENU_PAGE_FIRST + (int)p) == (int)per_page[p]);
	assert(per_page[0] == 8 && per_page[1] == 9 && per_page[2] == 5);
	assert(per_page[3] == 8 && per_page[4] == 2 && per_page[5] == 11);
}

static void test_bounds(void)
{
	char scratch[191];
	MenuItem item;
	/* The pages exist as a closed range 73..78 and nowhere else. */
	assert(MENU(count)(SPOONER_MENU_PAGE_FIRST - 1) == 0);
	assert(MENU(count)(SPOONER_MENU_PAGE_LAST + 1) == 0);
	assert(MENU(count)(0) == 0 && MENU(count)(58) == 0 && MENU(count)(96) == 0);
	for (int page = SPOONER_MENU_PAGE_FIRST; page <= SPOONER_MENU_PAGE_LAST; ++page) {
		int n = MENU(count)(page);
		assert(n > 0);
		assert(!MENU(item)(page, -1, &item, scratch));
		assert(!MENU(item)(page, n, &item, scratch));
		assert(MENU(item)(page, n - 1, &item, scratch));
	}
	assert(!MENU(item)(72, 0, &item, scratch));
	assert(!MENU(item)(79, 0, &item, scratch));
}

static void test_links(void)
{
	for (int page = SPOONER_MENU_PAGE_FIRST; page <= SPOONER_MENU_PAGE_LAST; ++page) {
		int n = MENU(count)(page);
		for (int i = 0; i < n; ++i) {
			MenuItem item = fetch(page, i);
			/* Static Spooner subpages, vehicle pages and generated browser pages. */
			if (item.type == 1) {
				int target = item.page;
				int spooner = target >= SPOONER_MENU_PAGE_FIRST && target <= SPOONER_MENU_PAGE_LAST;
				int generated = target == OL_SPOONER_DATABASE || target == OL_SPOONER_FAVOURITES || target == OL_SPOONER_CATEGORIES ||
				                target == 178 || target == 180 || target == 181;
				if (!spooner) assert(target == 38 || target == 39 || generated);
				assert(target != page);                      /* no self-link */
				assert(MENU(count)(target) > 0 || target == 38 || target == 39 || generated);
			}
		}
	}
	MenuItem spawn = fetch(SPOONER_MENU_PAGE_OBJECTS, 0);
	assert(fetch(SPOONER_MENU_PAGE_OBJECTS, 5).page == 180);
	assert(fetch(SPOONER_MENU_PAGE_OBJECTS, 6).page == 181);
	assert(fetch(SPOONER_MENU_PAGE_SPAWN, 5).page == 178);
	assert(spawn.type == 1 && spawn.page == SPOONER_MENU_PAGE_SPAWN);
	assert(fetch(SPOONER_MENU_PAGE_OBJECTS, 1).page == OL_SPOONER_DATABASE);
	assert(fetch(SPOONER_MENU_PAGE_SPAWN, 1).page == OL_SPOONER_FAVOURITES);
	assert(fetch(SPOONER_MENU_PAGE_SPAWN, 2).page == OL_SPOONER_CATEGORIES);
	MenuItem vehicles = fetch(SPOONER_MENU_PAGE_SPAWN, 8);
	assert(vehicles.type == 1 && vehicles.page == 38 && !vehicles.arg);
	MenuItem trailer = fetch(SPOONER_MENU_PAGE_TOWING, 2);
	assert(trailer.type == 1 && trailer.page == 39 && trailer.arg == 22);
	MenuItem marker = fetch(SPOONER_MENU_PAGE_TOWING, 10);
	assert(marker.type == 0 && marker.action == SPOONER_MENU_ACTION_TOW_PART && marker.arg == 22);
}

static void test_state(void)
{
	/* Every control row points at the module's own int32, not at a constant. */
	MenuItem freeze = fetch(SPOONER_MENU_PAGE_SETTINGS, 0);
	assert(freeze.type == 2 && freeze.value == &g_spoonerFreeze);
	MenuItem icons = fetch(SPOONER_MENU_PAGE_SETTINGS, 1);
	assert(icons.type == 2 && icons.value == &g_spoonerMapIcons);

	g_spoonerFreeze = 0;
	change(&freeze, 1);
	assert(g_spoonerFreeze == 1);
	MenuItem again = fetch(SPOONER_MENU_PAGE_SETTINGS, 0);
	assert(again.value == &g_spoonerFreeze);
	change(&again, 1);
	assert(g_spoonerFreeze == 0);

	MenuItem rain = fetch(SPOONER_MENU_PAGE_EXTRAS, 6);
	assert(rain.type == 2 && rain.value == &g_spoonerRain);
	change(&rain, 1);
	assert(g_spoonerRain == 1);
	change(&rain, 1);
	assert(g_spoonerRain == 0);

	MenuItem cash = fetch(SPOONER_MENU_PAGE_EXTRAS, 1);
	assert(cash.type == 3 && cash.value == &g_spoonerCash);
	assert(cash.min == 1000 && cash.max == 1000000 && cash.step == 1000); /* v0.6 p93 row 1 */
	g_spoonerCash = cash.min;
	change(&cash, 1);
	assert(g_spoonerCash == 2000);
	g_spoonerCash = cash.max;
	change(&cash, 1);
	assert(g_spoonerCash == 1000000); /* clamps, never steps past the end */
	change(&cash, -1);
	assert(g_spoonerCash == 999000);

	MenuItem max = fetch(SPOONER_MENU_PAGE_EXTRAS, 7);
	assert(max.type == 3 && max.value == &g_spoonerRainMax);
	assert(max.min == 4 && max.max == 30 && max.step == 2); /* v0.6 p93 row 7 */
	g_spoonerRainMax = 30;
	change(&max, 1);
	assert(g_spoonerRainMax == 30);

	/* The animal cycler wraps over the seven v0.6 groups; the array's last slot is the 0 terminator. */
	MenuItem animal = fetch(SPOONER_MENU_PAGE_EXTRAS, 4);
	assert(animal.type == 4 && animal.value == &g_spoonerAnimal);
	assert(animal.names == kSpoonerAnimals);
	assert(animal.min == 0 && animal.max == 6);
	for (int i = 0; i <= animal.max; ++i) assert(animal.names[i] && animal.names[i][0]);
	assert(!strcmp(animal.names[0], "Dogs") && !strcmp(animal.names[6], "Wild") && !animal.names[7]);
	g_spoonerAnimal = 0;
	change(&animal, -1);
	assert(g_spoonerAnimal == 6);
	change(&animal, 1);
	assert(g_spoonerAnimal == 0);
	g_spoonerAnimal = 0;
}

static void test_actions(void)
{
	int dispatched = 0;
	g_spoonerReq = 0;
	g_spoonerArg = 0;
	for (int page = SPOONER_MENU_PAGE_FIRST; page <= SPOONER_MENU_PAGE_LAST; ++page) {
		int n = MENU(count)(page);
		for (int i = 0; i < n; ++i) {
			MenuItem item = fetch(page, i);
			if (item.type != 0) continue;
			++dispatched;
			g_spoonerReq = 0;
			MENU(action)(item.action, item.arg);
			if (g_spoonerReq != item.action || g_spoonerArg != item.arg) {
				fprintf(stderr, "action %d arg %d not recorded\n", item.action, item.arg);
				assert(0);
			}
			/* Must stay inside the module's own action range. */
			assert(item.action >= SPOONER_MENU_ACTION_UNAVAILABLE && item.action <= SPOONER_MENU_ACTION_TOW_PART);
		}
	}
	assert(dispatched == 18); /* 17 parity actions plus the local attachment test. */
	/* Unknown actions from another page are ignored, not stored. */
	g_spoonerReq = -1;
	MENU(action)(0, 0);
	MENU(action)(219, 0);
	MENU(action)(229, 0);
	assert(g_spoonerReq == -1);
}

int main(void)
{
	test_rows();
	test_bounds();
	test_links();
	test_state();
	test_actions();
	puts("spooner menu: ok");
	return 0;
}
