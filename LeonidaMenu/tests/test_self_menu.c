/* Drives the real Self Menu module: prints every row of the eight pages and asserts the
 * invariants the shared menu code relies on (row shape per type, unique value slots,
 * self-contained subpage links, claimed/unclaimed v0.6 actions). */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "self_menu.h"

static const uint8_t kPages[] = {OL_SELF_PAGE,      OL_SELF_HEALTH_PAGE, OL_SELF_MOVE_PAGE,
                                 OL_SELF_ABILITIES_PAGE, OL_SELF_STEALTH_PAGE, OL_SELF_POSSESS_PAGE,
                                 OL_SELF_LOOK_PAGE, OL_SELF_FLIGHT_PAGE};

static int32_t* values[128];
static unsigned value_count;

/* Every editable row gets its own global: no two rows may share a value slot, or the
 * pad handler would move two settings at once. */
static void claim_value(MenuItem* item)
{
	assert(item->value);
	for (unsigned i = 0; i < value_count; ++i) assert(values[i] != item->value);
	assert(value_count < 128);
	values[value_count++] = item->value;
}

static void check_row(MenuItem* item)
{
	assert(item->label && item->label[0]);
	switch (item->type) {
	case 0: /* command: the action carries the meaning, arg may be sparse */
		assert(item->action);
		break;
	case 1: /* subpage: a Self page with rows, no action and no argument */
		assert(!item->action && !item->arg);
		assert(self_menu_page(item->page));
		assert(self_menu_count(item->page) > 0);
		break;
	case 2: /* toggle on its own global */
		assert(!item->action && !item->arg && !item->names && !item->text);
		assert(!item->min && !item->max && !item->step);
		claim_value(item);
		break;
	case 3: /* slider: ordered range, positive step, default inside the range */
		assert(!item->action && !item->arg && !item->names && !item->text);
		assert(item->min < item->max && item->step > 0);
		assert(*item->value >= item->min && *item->value <= item->max);
		claim_value(item);
		break;
	case 4: /* choice list: names[0..max] exist, max+1 is the terminator slot */
		assert(!item->text && item->names);
		assert(item->min == 0 && item->max > 0);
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
	printf("pages=%zu\n", sizeof kPages / sizeof kPages[0]);
	for (unsigned p = 0; p < sizeof kPages / sizeof kPages[0]; ++p) {
		int page = kPages[p];
		int32_t count = self_menu_count(page);
		const char* title = self_menu_title(page);
		assert(count > 0 && title && title[0]);
		printf("P|%d|%s|%d\n", page, title, count);
		for (int i = 0; i < count; ++i) {
			MenuItem item;
			char label[256];
			assert(self_menu_item(page, i, &item, label));
			check_row(&item);
			printf("R|%d|%d|%u|%u|%d|%s\n", page, i, item.type, item.action, item.arg, item.label);
		}
		/* One past the end and negative rows are refused without writing the row. */
		MenuItem untouched;
		memset(&untouched, 0xa5, sizeof untouched);
		assert(!self_menu_item(page, count, &untouched, 0));
		assert(!self_menu_item(page, -1, &untouched, 0));
		assert(untouched.type == 0xa5);
	}
	/* Foreign pages are refused: 0 is the main menu, 49 is the dynamic map page. */
	for (int page = 0; page < OL_SELF_PAGE; ++page) {
		assert(!self_menu_page(page));
		assert(self_menu_count(page) == 0);
		MenuItem item;
		char label[256];
		assert(!self_menu_item(page, 0, &item, label));
	}
	assert(!self_menu_page(49));
	assert(!self_menu_page(0));
	assert(!self_menu_page(999));
	assert(!strcmp(self_menu_title(0), "Self Menu"));
}

static void toggles_are_independent(void)
{
	MenuItem item;
	char label[256];
	for (unsigned p = 0; p < sizeof kPages / sizeof kPages[0]; ++p) {
		int32_t count = self_menu_count(kPages[p]);
		for (int i = 0; i < count; ++i) {
			assert(self_menu_item(kPages[p], i, &item, label));
			if (item.type != 2) continue;
			int32_t before = *item.value;
			assert(before == 0 || before == 1);
			*item.value ^= 1; /* what pad.c's change() does for a toggle */
			assert(*item.value == !before);
			*item.value = before;
		}
	}
}

static void actions(void)
{
	static const int claimed[][2] = {{43, 1}, {43, 2}, {43, 5}, {50, 1}, {50, 2}, {50, 3}, {50, 4},
	                              {50, 5}, {58, 257}, {58, 258}, {58, 259}, {58, 260},
	                              {58, 264}, {58, 265}, {58, 1285}};
	static const int refused[][2] = {{43, 0}, {43, 3}, {43, 4}, {50, 0}, {50, 6}, {58, 0},
	                              {58, 256}, {58, 261}, {58, 263}, {58, 1284}, {7, 1}, {0, 0}};

	uint32_t seq = g_selfReq;
	for (unsigned i = 0; i < sizeof claimed / sizeof claimed[0]; ++i) {
		assert(self_menu_action((uint8_t)claimed[i][0], claimed[i][1]));
		assert(g_selfAction == claimed[i][0] && g_selfArg == claimed[i][1]);
		assert(g_selfReq == ++seq);
	}
	for (unsigned i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
		assert(!self_menu_action((uint8_t)refused[i][0], refused[i][1]));
		assert(g_selfReq == seq);
	}
	/* The rows themselves must carry exactly the claimable pairs. */
	unsigned commands = 0;
	MenuItem item;
	char label[256];
	for (unsigned p = 0; p < sizeof kPages / sizeof kPages[0]; ++p)
		for (int32_t i = 0; i < self_menu_count(kPages[p]); ++i) {
			assert(self_menu_item(kPages[p], i, &item, label));
			if (item.type != 0 && !(item.type == 4 && item.action)) continue;
			++commands;
			uint32_t before = g_selfReq;
			assert(self_menu_action(item.action, item.arg));
			assert(g_selfReq == before + 1);
		}
	assert(commands == sizeof claimed / sizeof claimed[0]);
}

static void tick_leaves_state_alone(void)
{
	int32_t god = g_selfGod, health = g_selfHealth, arg = g_selfArg;
	uint32_t seq = g_selfReq;
	self_menu_tick();
	self_menu_tick();
	assert(g_selfGod == god && g_selfHealth == health && g_selfArg == arg && g_selfReq == seq);
}

int main(void)
{
	rows_and_shape();
	toggles_are_independent();
	actions();
	tick_leaves_state_alone();
	puts("state OK");
	return 0;
}
