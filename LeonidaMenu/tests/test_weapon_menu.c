/* Mechanics of the Weapon Menu module: page wiring, the shape of every row, where the toggles/sliders/choices
 * point and what each v0.6 action maps to. The row-by-row comparison with the v0.6 reference lives in
 * test_weapon_menu.py, which reads the "F" dump this program prints; this file only proves the row data is
 * internally sound, so the two halves together cover both parity and mechanics. */
#include "weapon_menu.h"
#include <stdio.h>
#include <string.h>

enum { MENU_ROWS_MAX = WEAPON_MENU_TOTAL_ROWS };

static int failures;

#define CHECK(cond)                                                                                                    \
	do {                                                                                                               \
		if (!(cond)) {                                                                                                 \
			printf("FAIL\t%d\t%s\n", __LINE__, #cond);                                                                 \
			++failures;                                                                                                \
		}                                                                                                              \
	} while (0)

static const int kPages[] = {WEAPON_MENU_PAGE,    WEAPON_INVENTORY_PAGE, WEAPON_AIMBOT_PAGE,
                             WEAPON_BULLETS_PAGE, WEAPON_FUNGUNS_PAGE,   WEAPON_GUNMODES_PAGE};
static const int kPageRows[] = {WEAPON_MENU_ROWS,    WEAPON_INVENTORY_ROWS, WEAPON_AIMBOT_ROWS,
                                WEAPON_BULLETS_ROWS, WEAPON_FUNGUNS_ROWS,   WEAPON_GUNMODES_ROWS};
static const char* const kPageTitles[] = {WEAPON_MENU_TITLE,    WEAPON_INVENTORY_TITLE, WEAPON_AIMBOT_TITLE,
                                          WEAPON_BULLETS_TITLE, WEAPON_FUNGUNS_TITLE,   WEAPON_GUNMODES_TITLE};
static const int kSubPages[] = {WEAPON_INVENTORY_PAGE, WEAPON_AIMBOT_PAGE, WEAPON_BULLETS_PAGE, WEAPON_FUNGUNS_PAGE,
                                WEAPON_GUNMODES_PAGE};

/* Every action a v0.6 weapon row still carries, and the request it must record. The retired 41/3
 * (Give all weapons) is deliberately absent: it must record nothing, see the end of main(). */
static const struct {
	unsigned action;
	int32_t arg;
	int32_t request;
} kActions[] = {
    {WEAPON_ACTION_AMMO, 1, WEAPON_REQ_MAX_AMMO},          {WEAPON_ACTION_AMMO, 2, WEAPON_REQ_REFILL_CLIP},
    {WEAPON_ACTION_AMMO, 4, WEAPON_REQ_REMOVE_ALL},        {WEAPON_ACTION_AMMO, 5, WEAPON_REQ_PUT_BACK},
    {WEAPON_ACTION_AMMO, 6, WEAPON_REQ_NEXT_CARRIED},      {WEAPON_ACTION_AMMO, 7, WEAPON_REQ_RESET_OWNED},
    {WEAPON_ACTION_TYPE, 2, WEAPON_REQ_TYPE_NAME},         {WEAPON_ACTION_ITEM, 770, WEAPON_REQ_GIVE_PARACHUTE},
    {WEAPON_ACTION_ITEM, 774, WEAPON_REQ_SAVE_LOADOUT},    {WEAPON_ACTION_ITEM, 775, WEAPON_REQ_RESTORE_LOADOUT},
};

static int expected_request(unsigned action, int32_t arg)
{
	for (unsigned i = 0; i < sizeof kActions / sizeof *kActions; ++i)
		if (kActions[i].action == action && kActions[i].arg == arg) return kActions[i].request;
	return -1;
}

static int in_state(const int32_t* value)
{
	return value >= (const int32_t*)&g_weapon && value < (const int32_t*)(&g_weapon + 1) &&
	       (size_t)((const char*)value - (const char*)&g_weapon) % sizeof(int32_t) == 0;
}

static unsigned names(const char* const* list)
{
	unsigned n = 0;
	while (list[n]) ++n;
	return n;
}

static int changed_fields(const WeaponMenuState* before)
{
	const int32_t* a = (const int32_t*)before;
	const int32_t* b = (const int32_t*)&g_weapon;
	unsigned n = (unsigned)(sizeof g_weapon / sizeof(int32_t));
	int changed = 0;
	for (unsigned i = 0; i < n; ++i) changed += a[i] != b[i];
	return changed;
}

int main(void)
{
	MenuItem item;
	char label[8];
	const int32_t* seen[MENU_ROWS_MAX];
	unsigned seen_n = 0;

	CHECK(WEAPON_MENU_TOTAL_ROWS == 82);
	CHECK(sizeof g_weapon == 52 * sizeof(int32_t));

	for (unsigned p = 0; p < sizeof kPages / sizeof *kPages; ++p) {
		int page = kPages[p];
		printf("C\t%d\t%d\n", page, weapon_menu_count(page));
		CHECK(weapon_menu_count(page) == kPageRows[p]);
		CHECK(weapon_menu_title(page) && !strcmp(weapon_menu_title(page), kPageTitles[p]));
		for (int row = 0; row < kPageRows[p]; ++row) {
			memset(&item, 0, sizeof item);
			memset(label, 0, sizeof label);
			CHECK(weapon_menu_item(page, row, &item, label) == 1);
			printf("F\t%d\t%d\t%u\t%u\t%u\t%d\t%s\n", page, row, (unsigned)item.type, (unsigned)item.page,
			       (unsigned)item.action, item.arg, item.label);
			CHECK(item.label && *item.label);
			/* v0.7.1 removed the v0.6 row "Give all weapons" (41/3); no page may carry it back. */
			CHECK(strcmp(item.label, "Give all weapons") && !(item.action == WEAPON_ACTION_AMMO && item.arg == 3));
			CHECK(item.type <= 4 || item.type == 6 || item.type == MENU_ITEM_BROWSE);
			if (item.type == 1) {
				int found = 0;
				for (unsigned s = 0; s < sizeof kSubPages / sizeof *kSubPages; ++s) found += item.page == kSubPages[s];
				CHECK(found == 1); /* a submenu row must land on one of the module's own pages */
			} else {
				CHECK(item.page == 0);
			}
			if (item.type == MENU_ITEM_BROWSE || item.type == 6) CHECK(item.action == 0 && !item.value && !item.names);
			if (item.type == 0) {
				CHECK(item.action != 0 && !item.value && !item.names);
				CHECK(expected_request(item.action, item.arg) >= 0);
				if (expected_request(item.action, item.arg) < 0) printf("MISSING\t%s\n", item.label);
			}
			if (item.type == 2)
				CHECK(in_state(item.value) && item.min == 0 && item.max == 0 && item.step == 0 && !item.names);
			if (item.type == 3) {
				CHECK(in_state(item.value) && item.step > 0 && item.min < item.max && !item.names);
				CHECK(*item.value >= item.min && *item.value <= item.max);
			}
			if (item.type == 4) {
				CHECK(in_state(item.value) && item.names && item.names[0]);
				if (item.names && item.max >= 0) {
					CHECK(item.max == (int)names(item.names) - 1);
					CHECK(item.names[item.max] != 0 && item.names[item.max + 1] == 0);
				}
				CHECK(*item.value >= 0 && *item.value <= item.max);
			}
			if (item.value) {
				for (unsigned s = 0; s < seen_n; ++s) CHECK(seen[s] != item.value); /* one field per row */
				CHECK(seen_n < MENU_ROWS_MAX);
				seen[seen_n++] = item.value;
			}
		}
	}
	CHECK(weapon_menu_count(WEAPON_MENU_PAGE - 1) == 0);
	CHECK(weapon_menu_count(WEAPON_GUNMODES_PAGE + 1) == 0);
	CHECK(weapon_menu_title(WEAPON_GUNMODES_PAGE + 1) == 0);
	CHECK(weapon_menu_item(WEAPON_MENU_PAGE, -1, &item, label) == 0);
	CHECK(weapon_menu_item(WEAPON_MENU_PAGE, WEAPON_MENU_ROWS, &item, label) == 0);
	CHECK(weapon_menu_item(WEAPON_MENU_PAGE - 1, 0, &item, label) == 0);
	CHECK(weapon_menu_item(WEAPON_MENU_PAGE, 0, 0, label) == 0);

	/* A toggle owns exactly its own field: change() is a compare-free XOR for type 2. */
	WeaponMenuState before = g_weapon;
	CHECK(weapon_menu_item(WEAPON_MENU_PAGE, 10, &item, label));
	CHECK(!strcmp(item.label, "Infinite ammo") && item.type == 2);
	*item.value ^= 1;
	CHECK(changed_fields(&before) == 1 && g_weapon.infiniteAmmo == 1);
	*item.value ^= 1;
	CHECK(changed_fields(&before) == 0);

	/* A slider moves in its step, clamped by change()'s range check. */
	CHECK(weapon_menu_item(WEAPON_FUNGUNS_PAGE, 9, &item, label));
	CHECK(!strcmp(item.label, "Grab reach (m)") && item.type == 3);
	CHECK(item.min == 20 && item.max == 300 && item.step == 10); /* v0.6 p223 row 9 */
	CHECK(g_weapon.grabReach == 120);                            /* v0.6 default */
	*item.value += item.step;
	CHECK(g_weapon.grabReach == 130);
	*item.value = item.min; /* change() clamps a step below min back to min */
	CHECK(g_weapon.grabReach == 20);
	g_weapon = before;

	for (unsigned i = 0; i < sizeof kActions / sizeof *kActions; ++i) {
		g_weapon.request = WEAPON_REQ_NONE;
		g_weapon.handled = 0;
		weapon_menu_action(kActions[i].action, kActions[i].arg);
		CHECK(g_weapon.request == kActions[i].request);
		CHECK(g_weapon.handled == 1);
		CHECK(weapon_menu_take() == kActions[i].request);
		CHECK(g_weapon.request == WEAPON_REQ_NONE);
		CHECK(weapon_menu_take() == WEAPON_REQ_NONE);
	}
	g_weapon.request = WEAPON_REQ_NONE;
	g_weapon.handled = 0;
	weapon_menu_action(WEAPON_ACTION_AMMO, 8);
	weapon_menu_action(WEAPON_ACTION_AMMO, 0);
	weapon_menu_action(WEAPON_ACTION_TYPE, 1);
	weapon_menu_action(WEAPON_ACTION_ITEM, 771);
	weapon_menu_action(99, 0);
	weapon_menu_action(0, 0);
	CHECK(g_weapon.request == WEAPON_REQ_NONE && g_weapon.handled == 0);

	/* The retired 41/3 records nothing, neither directly nor through the guarded try path, and it never
	 * overwrites a request another row posted. weapon_loadout_tick refuses a stale value without a grant. */
	weapon_menu_action(WEAPON_ACTION_AMMO, 3);
	CHECK(g_weapon.request == WEAPON_REQ_NONE && g_weapon.handled == 0);
	CHECK(weapon_menu_try_action(WEAPON_ACTION_AMMO, 3) == 0);
	CHECK(g_weapon.request == WEAPON_REQ_NONE && g_weapon.handled == 0);
	g_weapon.request = WEAPON_REQ_PUT_BACK;
	weapon_menu_action(WEAPON_ACTION_AMMO, 3);
	CHECK(g_weapon.request == WEAPON_REQ_PUT_BACK && g_weapon.handled == 0);
	g_weapon.request = WEAPON_REQ_NONE;

	printf("failures\t%d\n", failures);
	return failures != 0;
}
