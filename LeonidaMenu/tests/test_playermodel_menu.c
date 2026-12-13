/* Drives the real Player Model module: prints every row of the five pages and asserts the
 * invariants the shared menu code relies on (row shape per type, unique value slots,
 * self-contained or existing subpage links, claimed/unclaimed v0.6 actions). */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "playermodel_menu.h"
#include "community_presets_menu.h"

static const uint8_t kPages[] = {OL_PM_OPTIONS_PAGE, OL_PM_PRESETS_PAGE, OL_PM_SOFTSWAP_PAGE,
                                 OL_PM_JASON_PAGE, OL_PM_LUCIA_PAGE};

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
	case 0: /* command: the action carries the meaning */
		assert(item->action);
		assert(!item->value && !item->names && !item->text);
		break;
	case 1: /* subpage: a Player Model page, or one of the pages the open menu already has */
		assert(!item->action && item->page);
		assert(!item->value && !item->names && !item->text);
		if (playermodel_menu_page(item->page)) {
			assert(playermodel_menu_count(item->page) > 0);
		} else {
			/* 20 = Outfit Changer > Ready outfits, 52 = Saved outfits (XML): both exist in kPages/dynamic code */
			assert(item->page == 20 || item->page == COMMUNITY_OUTFIT_MENU_PAGE);
		}
		break;
	case 2: /* toggle on its own global */
		assert(!item->action && !item->arg && !item->names && !item->text);
		assert(!item->min && !item->max && !item->step);
		assert(*item->value == 0 || *item->value == 1);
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
		assert(*item->value >= 0 && *item->value <= item->max);
		break;
	case 5: /* read-only text: a text, never a value */
		assert(!item->action && !item->arg && !item->page && !item->value && !item->names);
		assert(item->text); /* may be empty: v0.6 fills the .bss texts at run time */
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
		int32_t count = playermodel_menu_count(page);
		const char* title = playermodel_menu_title(page);
		assert(playermodel_menu_page(page));
		assert(count > 0 && title && title[0]);
		printf("P|%d|%s|%d\n", page, title, count);
		for (int i = 0; i < count; ++i) {
			MenuItem item;
			char label[256];
			assert(playermodel_menu_item(page, i, &item, label));
			check_row(&item);
			printf("R|%d|%d|%u|%u|%d|%s\n", page, i, item.type, item.action, item.arg, item.label);
			if (item.type == 5) printf("T|%d|%d|%s\n", page, i, item.text);
			if (item.type == 1) printf("L|%d|%d|%d\n", page, i, item.page);
		}
		/* One past the end and negative rows are refused without writing the row. */
		MenuItem untouched;
		memset(&untouched, 0xa5, sizeof untouched);
		assert(!playermodel_menu_item(page, count, &untouched, 0));
		assert(!playermodel_menu_item(page, -1, &untouched, 0));
		assert(untouched.type == 0xa5);
	}
	/* Foreign pages are refused: 0 is the main menu, 19 the existing Player Model Menu, 52 saved outfits. */
	int foreign[] = {0, 17, 19, 20, 22, 50, 52, 84, 135, 143, 999};
	for (unsigned i = 0; i < sizeof foreign / sizeof foreign[0]; ++i) {
		assert(!playermodel_menu_page(foreign[i]));
		assert(playermodel_menu_count(foreign[i]) == 0);
		assert(!playermodel_menu_item(foreign[i], 0, 0, 0));
	}
	assert(!strcmp(playermodel_menu_title(0), "Player Model Menu"));
}

/* v0.6 defaults read from the ELF row records (parity/v06/row-metadata.json). */
static void v06_defaults(void)
{
	assert(g_pmSlot == 1);          /* .data 0x1186a8 initial 1, range 1..20 */
	assert(g_pmAnimalAttack == 1);  /* .data 0x11928c initial 1 */
	assert(g_pmRandomEvery == 0);   /* .bss 0x182374 */
	assert(g_pmLockOutfit == 0 && g_pmKeepLook == 0 && g_pmKeepWeapons == 0);
	assert(g_pmLuciaAnims == 0 && g_pmJasonAnims == 0);
	assert(g_pmLuciaPlays == 0 && g_pmJasonPlays == 0 && g_pmKeepWalkVoice == 0);
}

static void actions(void)
{
	/* Every (page, action, arg) the rows carry is claimed and published. */
	static const int claimed[][3] = {
	    {OL_PM_OPTIONS_PAGE, 53, 1}, {OL_PM_OPTIONS_PAGE, 50, 2}, {OL_PM_OPTIONS_PAGE, 52, 40},
	    {OL_PM_PRESETS_PAGE, 52, 1}, {OL_PM_PRESETS_PAGE, 52, 2}, {OL_PM_PRESETS_PAGE, 52, 3},
	    {OL_PM_PRESETS_PAGE, 52, 4}, {OL_PM_PRESETS_PAGE, 52, 6}, {OL_PM_PRESETS_PAGE, 52, 14},
	    {OL_PM_PRESETS_PAGE, 52, 5}, {OL_PM_PRESETS_PAGE, 52, 7}, {OL_PM_PRESETS_PAGE, 52, 13},
	    {OL_PM_JASON_PAGE, 52, 20}, {OL_PM_LUCIA_PAGE, 52, 21},
	};
	static const int refused[][3] = {
	    {OL_PM_OPTIONS_PAGE, 52, 1}, {OL_PM_OPTIONS_PAGE, 52, 0}, {OL_PM_PRESETS_PAGE, 53, 1},
	    {OL_PM_PRESETS_PAGE, 50, 2}, {OL_PM_PRESETS_PAGE, 52, 40}, {OL_PM_PRESETS_PAGE, 52, 8},
	    {OL_PM_PRESETS_PAGE, 52, 20}, {OL_PM_PRESETS_PAGE, 52, 21}, {OL_PM_JASON_PAGE, 52, 21},
	    {OL_PM_LUCIA_PAGE, 52, 20}, {OL_PM_SOFTSWAP_PAGE, 52, 1}, {OL_PM_PRESETS_PAGE, 43, 1},
	    {OL_PM_PRESETS_PAGE, 58, 257}, {19, 52, 1}, {0, 0, 0},
	};
	uint32_t seq = g_pmReq;
	for (unsigned i = 0; i < sizeof claimed / sizeof claimed[0]; ++i) {
		assert(playermodel_menu_action(claimed[i][0], (uint8_t)claimed[i][1], claimed[i][2]));
		assert(g_pmPage == claimed[i][0] && g_pmAction == claimed[i][1] && g_pmArg == claimed[i][2]);
		assert(g_pmReq == ++seq);
	}
	for (unsigned i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
		assert(!playermodel_menu_action(refused[i][0], (uint8_t)refused[i][1], refused[i][2]));
		assert(g_pmReq == seq);
	}
	/* The rows themselves must carry exactly the claimable pairs. */
	unsigned commands = 0;
	MenuItem item;
	char label[256];
	for (unsigned p = 0; p < sizeof kPages / sizeof kPages[0]; ++p)
		for (int32_t i = 0; i < playermodel_menu_count(kPages[p]); ++i) {
			assert(playermodel_menu_item(kPages[p], i, &item, label));
			if (item.type != 0) continue;
			++commands;
			uint32_t before = g_pmReq;
			assert(playermodel_menu_action(kPages[p], item.action, item.arg));
			assert(g_pmReq == before + 1);
		}
	assert(commands == sizeof claimed / sizeof claimed[0]);
}

static void tick_keeps_the_request(void)
{
	int32_t slot = g_pmSlot;
	g_pmReq = 0;
	playermodel_menu_action(OL_PM_PRESETS_PAGE, 52, 2);
	assert(g_pmReq == 1 && g_pmAction == 52 && g_pmArg == 2);
	playermodel_menu_tick();
	playermodel_menu_tick();
	/* The menu tick only refreshes the read-only texts; the request stays for the effect layer. */
	assert(g_pmReq == 1 && g_pmAction == 52 && g_pmArg == 2 && g_pmSlot == slot);
	/* "In this slot" describes the slot the slider points at; an untouched store says so. */
	assert(strstr(g_pmSlotText, "empty"));
	g_pmReq = 0;
}

int main(void)
{
	rows_and_shape();
	v06_defaults();
	actions();
	tick_keeps_the_request();
	puts("state OK");
	return 0;
}
