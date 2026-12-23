/* Host test of weapon_effects.c against tests/fx_host_stub.c. The stub is compiled with
 * -Dfx_native=fx_stub_native (see test_weapon_effects.py) so this file can layer the two pointer-out natives of
 * the v0.6 weapon block on top of the unchanged stub: v0.6 reads the held weapon and the max ammo through a
 * pointer slot, which the stub records but cannot fill. Every expected slot below is the v0.6 call site. */
#include "fx.h"
#include "weapon_effects.h"
#include "weapon_menu.h"
#include <stdio.h>
#include <string.h>

typedef struct FxHostCall {
	uint64_t handler;
	int slots;
	uint64_t args[12];
} FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern uint64_t fx_host_rule_handler[16];
extern uint64_t fx_host_rule_result[16][4];
extern int fx_host_rules;
extern FxEntity fx_host_player;
extern int fx_host_ok, fx_host_fail;
void fx_host_reset(void);
void fx_stub_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]);

enum {
	N_HELD = 0x717d7e0,     /* v0.6 0x6d7d7e0, FUN_0015c18a */
	N_AMMO_ITEM = 0x7186020, /* v0.6 0x6d86020, FUN_00168e48 */
	N_AMMO_MAX = 0x7177200,  /* v0.6 0x6d77200, FUN_00168e48 */
	N_SET_COUNT = 0x717a720, /* v0.6 0x6d7a720, FUN_00168e48 */
	N_REFILL = 0x717eb00,    /* v0.6 0x6d7eb00, .text 0x18962 */
	N_INFINITE = 0x717cbc0,  /* v0.6 0x6d7cbc0, .text 0x18fee */
	N_NORELOAD = 0x7183800,  /* v0.6 0x6d83800, .text 0x19058 */
};

static uint32_t t_held;
static int32_t t_max;
static int failures;

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	fx_stub_native(handler, args, slots, out);
	if (handler == N_HELD && slots == 5 && args[2]) *(uint32_t*)(uintptr_t)args[2] = t_held;
	if (handler == N_AMMO_MAX && slots == 4 && args[2]) *(int32_t*)(uintptr_t)args[2] = t_max;
}

/* weapon_give.c talks to the keyboard through osk.c, which is not part of this harness: the OSK stays
 * unavailable, so the 53/2 request keeps pending exactly as the unresolved-rows test below expects. */
int ol_osk_open(const char* title, const char* def) { (void)title; (void)def; return 0; }
int ol_osk_poll(char* out, unsigned cap) { (void)out; (void)cap; return 0; }
int32_t ol_osk_state_value(void) { return 1; } /* closed, but open() refuses */

#define CHECK(cond)                                                                                                    \
	do {                                                                                                               \
		if (!(cond)) {                                                                                                 \
			printf("FAIL\t%d\t%s\n", __LINE__, #cond);                                                                 \
			++failures;                                                                                                \
		}                                                                                                              \
	} while (0)

static const FxEntity kPlayer = {{0x1111, 0x2222}};
static const FxEntity kNobody = {{0, 0}};

static int is_call(int i, uint64_t handler, int slots)
{
	return i < fx_host_count && fx_host_calls[i].handler == handler && fx_host_calls[i].slots == slots &&
	       fx_host_calls[i].args[0] == kPlayer.slot[0] && fx_host_calls[i].args[1] == kPlayer.slot[1];
}

static int count_calls(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i) n += fx_host_calls[i].handler == handler;
	return n;
}

static void fresh(void)
{
	fx_host_reset();
	fx_host_player = kPlayer;
	t_held = 0;
	t_max = 0;
}

static int press(uint8_t action, int32_t arg, int page)
{
	weapon_menu_action(action, arg); /* what pad.c does first */
	return weapon_effects_action(page, action, arg);
}

static void test_max_ammo(void)
{
	fresh();
	t_held = 0x63701876; /* list entry 0 */
	t_max = 250;
	fx_host_rule_handler[0] = N_AMMO_ITEM;
	fx_host_rule_result[0][0] = 0xdeadbeef743d4f54u; /* only the low dword is the item (mov r12d,[r14]) */
	fx_host_rules = 1;
	CHECK(press(41, 1, WEAPON_MENU_PAGE) == 1);
	CHECK(fx_host_count == 4);
	CHECK(is_call(0, N_HELD, 5) && fx_host_calls[0].args[2] != 0 && fx_host_calls[0].args[3] == 0 &&
	      fx_host_calls[0].args[4] == 0);
	CHECK(is_call(1, N_AMMO_ITEM, 3) && fx_host_calls[1].args[2] == 0x63701876);
	CHECK(is_call(2, N_AMMO_MAX, 4) && fx_host_calls[2].args[2] != 0 && fx_host_calls[2].args[3] == 0x63701876);
	CHECK(is_call(3, N_SET_COUNT, 5) && fx_host_calls[3].args[2] == 0x743d4f54 && fx_host_calls[3].args[3] == 250 &&
	      fx_host_calls[3].args[4] == 0);
	CHECK(g_weapon.request == WEAPON_REQ_NONE);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);
}

static void test_max_ammo_guards(void)
{
	/* .text 0x18927..0x18939: no held weapon, 0xa2719263 and 0x5595784f skip the setter but finish the request */
	static const uint32_t kSkip[] = {0, 0xa2719263, 0x5595784f};
	for (unsigned i = 0; i < 3; ++i) {
		fresh();
		t_held = kSkip[i];
		t_max = 250;
		CHECK(press(41, 1, WEAPON_MENU_PAGE) == 1);
		CHECK(fx_host_count == 1 && is_call(0, N_HELD, 5));
		CHECK(g_weapon.request == WEAPON_REQ_NONE);
	}
	/* FUN_00168e48: no ammo item (result 0) or max <= 0 -> no setter */
	fresh();
	t_held = 0x63701876;
	t_max = 250;
	CHECK(press(41, 1, WEAPON_MENU_PAGE) == 1);
	CHECK(fx_host_count == 3 && count_calls(N_SET_COUNT) == 0);
	fresh();
	t_held = 0x63701876;
	t_max = 0;
	fx_host_rule_handler[0] = N_AMMO_ITEM;
	fx_host_rule_result[0][0] = 0x743d4f54;
	fx_host_rules = 1;
	CHECK(press(41, 1, WEAPON_MENU_PAGE) == 1);
	CHECK(fx_host_count == 3 && count_calls(N_SET_COUNT) == 0);
}

static void test_refill_clip(void)
{
	fresh();
	CHECK(press(41, 2, WEAPON_MENU_PAGE) == 1);
	/* .text 0x18945: value 2 goes straight to the 2-slot native; the held hash is read first (0x18915) */
	CHECK(fx_host_count == 2);
	CHECK(is_call(0, N_HELD, 5));
	CHECK(is_call(1, N_REFILL, 2));
	CHECK(g_weapon.request == WEAPON_REQ_NONE);
	CHECK(fx_host_ok == 1);
}

static void test_no_player_keeps_the_request(void)
{
	fresh();
	fx_host_player = kNobody;
	CHECK(press(41, 2, WEAPON_MENU_PAGE) == 0);
	CHECK(fx_host_count == 0);
	CHECK(g_weapon.request == WEAPON_REQ_REFILL_CLIP); /* v0.6 keeps 0x1582dc until FUN_0015c598 succeeds */
	weapon_effects_tick();
	CHECK(fx_host_count == 0 && g_weapon.request == WEAPON_REQ_REFILL_CLIP);
	fx_host_player = kPlayer;
	weapon_effects_tick();
	CHECK(count_calls(N_REFILL) == 1);
	CHECK(g_weapon.request == WEAPON_REQ_NONE);
	weapon_effects_tick();
	CHECK(count_calls(N_REFILL) == 1); /* runs once */
}

static uintptr_t t_inventory;
static uint32_t t_chutes;
static unsigned t_count_queries, t_gives;
static int t_accept;

uintptr_t cons_game_inventory(void) { return t_inventory; }
uint32_t cons_game_have(uintptr_t inv, uint32_t item)
{
	CHECK(inv == t_inventory && inv != 0 && item == 0x02874ce7u);
	++t_count_queries;
	return t_chutes;
}
uint32_t cons_game_give(uintptr_t inv, uint32_t item, int32_t amount, uint32_t* invalid)
{
	CHECK(inv == t_inventory && inv != 0 && item == 0x02874ce7u && amount == 1);
	++t_gives;
	*invalid = 0;
	return t_accept ? 42 : 0;
}

static void test_parachute(void)
{
	MenuItem row;
	fresh();
	CHECK(weapon_menu_item(WEAPON_INVENTORY_PAGE, 10, &row, NULL));
	CHECK(press(row.action, row.arg, WEAPON_INVENTORY_PAGE) == 0);
	weapon_effects_tick();
	CHECK(t_count_queries == 0 && t_gives == 0 && fx_host_fail == 1);
	CHECK(g_weapon.request == WEAPON_REQ_NONE);

	fresh();
	t_inventory = 0x10000;
	t_accept = 1;
	CHECK(press(row.action, row.arg, WEAPON_INVENTORY_PAGE) == 0);
	weapon_effects_tick();
	weapon_effects_tick();
	CHECK(t_count_queries == 1 && t_gives == 1 && fx_host_ok == 1);
	t_chutes = 1;
	press(row.action, row.arg, WEAPON_INVENTORY_PAGE);
	weapon_effects_tick();
	CHECK(t_count_queries == 2 && t_gives == 1);
}

static void test_infinite_parachutes(void)
{
	MenuItem row;
	CHECK(weapon_menu_item(WEAPON_INVENTORY_PAGE, 11, &row, NULL));
	CHECK(row.value == &g_weapon.infiniteParachutes);
	*row.value = 1;
	t_chutes = 0;
	t_accept = 0;
	for (int i = 0; i < 240; ++i) weapon_effects_tick();
	CHECK(t_count_queries == 6 && t_gives == 4); /* four phases, only three attempts */
	t_chutes = 1;
	for (int i = 0; i < 60; ++i) weapon_effects_tick();
	CHECK(t_gives == 4);
	t_chutes = 0;
	for (int i = 0; i < 60; ++i) weapon_effects_tick();
	CHECK(t_gives == 5); /* replenishes after a confirmed stocked interval */
	*row.value = 0;
	for (int i = 0; i < 60; ++i) weapon_effects_tick();
	CHECK(t_gives == 5);
}

static void test_unresolved_rows_stay_requests(void)
{
	static const struct {
		uint8_t action;
		int32_t arg;
		int page;
		int32_t request;
	} kRows[] = {
	    /* 41/3 (Give all weapons) is retired and checked below: it must record no request at all. */
	    {41, 4, WEAPON_INVENTORY_PAGE, WEAPON_REQ_REMOVE_ALL},
	    {41, 5, WEAPON_INVENTORY_PAGE, WEAPON_REQ_PUT_BACK},        {41, 6, WEAPON_INVENTORY_PAGE, WEAPON_REQ_NEXT_CARRIED},
	    {41, 7, WEAPON_INVENTORY_PAGE, WEAPON_REQ_RESET_OWNED},     {53, 2, WEAPON_MENU_PAGE, WEAPON_REQ_TYPE_NAME},
	    {58, 774, WEAPON_INVENTORY_PAGE, WEAPON_REQ_SAVE_LOADOUT}, {58, 775, WEAPON_INVENTORY_PAGE, WEAPON_REQ_RESTORE_LOADOUT},
	};
	for (unsigned i = 0; i < sizeof kRows / sizeof *kRows; ++i) {
		fresh();
		CHECK(press(kRows[i].action, kRows[i].arg, kRows[i].page) == 0);
		CHECK(fx_host_count == 0);
		CHECK(g_weapon.request == kRows[i].request);
		weapon_effects_tick();
		CHECK(fx_host_count == 0);
		CHECK(g_weapon.request == kRows[i].request);
		CHECK(fx_host_ok == 0);
	}
	weapon_menu_take();
	fresh();
	press(41, 3, WEAPON_INVENTORY_PAGE);
	weapon_effects_tick();
	CHECK(g_weapon.request == WEAPON_REQ_NONE && fx_host_count == 0 && fx_host_ok == 0);
	weapon_menu_take();
}

static void test_foreign_pages_and_actions(void)
{
	fresh();
	CHECK(weapon_effects_action(89, 41, 1) == 0);
	CHECK(weapon_effects_action(96, 41, 2) == 0);
	CHECK(weapon_effects_action(WEAPON_MENU_PAGE, 43, 1) == 0);
	CHECK(weapon_effects_action(WEAPON_MENU_PAGE, 41, 0) == 0);
	CHECK(weapon_effects_action(WEAPON_MENU_PAGE, 41, 8) == 0);
	CHECK(fx_host_count == 0 && g_weapon.request == WEAPON_REQ_NONE);
	/* without pad.c's weapon_menu_action() in front the module still performs the row */
	CHECK(weapon_effects_action(WEAPON_MENU_PAGE, 41, 2) == 1);
	CHECK(count_calls(N_REFILL) == 1 && g_weapon.request == WEAPON_REQ_NONE);
}

/* Runs ticks until the toggles have been quiet for a whole 30-tick period, so the next test starts clean. */
static void test_toggles(void)
{
	int inf, rel;
	fresh();
	g_weapon.infiniteAmmo = 0;
	g_weapon.noReload = 0;
	for (int i = 0; i < 60; ++i) weapon_effects_tick();
	CHECK(fx_host_count == 0); /* .text 0x1867f gate: nothing set, nothing called (not even PLAYER_PED_ID users) */

	/* on edge: one call with slot 2 = 1 */
	g_weapon.infiniteAmmo = 1;
	weapon_effects_tick();
	CHECK(fx_host_count == 1 && is_call(0, N_INFINITE, 3) && fx_host_calls[0].args[2] == 1);

	/* held on: refreshed once per 30 ticks, never more */
	fresh();
	for (int i = 0; i < 90; ++i) weapon_effects_tick();
	inf = count_calls(N_INFINITE);
	CHECK(inf == 3 && fx_host_count == 3);
	for (int i = 0; i < fx_host_count; ++i) CHECK(is_call(i, N_INFINITE, 3) && fx_host_calls[i].args[2] == 1);

	/* off edge undoes: one call with slot 2 = 0, then silence */
	fresh();
	g_weapon.infiniteAmmo = 0;
	weapon_effects_tick();
	CHECK(fx_host_count == 1 && is_call(0, N_INFINITE, 3) && fx_host_calls[0].args[2] == 0);
	for (int i = 0; i < 60; ++i) weapon_effects_tick();
	CHECK(fx_host_count == 1);

	/* no reload: same shape on its own native */
	fresh();
	g_weapon.noReload = 1;
	weapon_effects_tick();
	CHECK(fx_host_count == 1 && is_call(0, N_NORELOAD, 3) && fx_host_calls[0].args[2] == 1);
	fresh();
	for (int i = 0; i < 90; ++i) weapon_effects_tick();
	rel = count_calls(N_NORELOAD);
	CHECK(rel == 3 && fx_host_count == 3);
	fresh();
	g_weapon.noReload = 0;
	weapon_effects_tick();
	CHECK(fx_host_count == 1 && is_call(0, N_NORELOAD, 3) && fx_host_calls[0].args[2] == 0);

	/* both on in the same tick: infinite ammo first (0x18fee before 0x19058) */
	fresh();
	g_weapon.infiniteAmmo = 1;
	g_weapon.noReload = 1;
	weapon_effects_tick();
	CHECK(fx_host_count == 2 && is_call(0, N_INFINITE, 3) && is_call(1, N_NORELOAD, 3));

	/* no player: the edge is not consumed, it is applied when the ped is back */
	fresh();
	fx_host_player = kNobody;
	g_weapon.infiniteAmmo = 0;
	g_weapon.noReload = 0;
	weapon_effects_tick();
	CHECK(fx_host_count == 0);
	fx_host_player = kPlayer;
	weapon_effects_tick();
	CHECK(fx_host_count == 2 && is_call(0, N_INFINITE, 3) && fx_host_calls[0].args[2] == 0 &&
	      is_call(1, N_NORELOAD, 3) && fx_host_calls[1].args[2] == 0);
}

static void test_weapon_list_shape(void)
{
	CHECK(sizeof kWeaponList == 0x6f * 0x1c);
	CHECK(kWeaponList[0].hash == 0x63701876 && kWeaponList[0].ammo == 0x743d4f54);
	CHECK(kWeaponList[110].hash == 0xd17e2826 && kWeaponList[110].group == 0x0d);
}

int main(int argc, char** argv)
{
	if (argc > 1 && !strcmp(argv[1], "table")) { /* raw table bytes for the byte compare with the v0.6 ELF */
		fwrite(kWeaponList, 1, sizeof kWeaponList, stdout);
		return 0;
	}
	test_max_ammo();
	test_max_ammo_guards();
	test_refill_clip();
	test_no_player_keeps_the_request();
	test_unresolved_rows_stay_requests();
	test_parachute();
	test_infinite_parachutes();
	test_foreign_pages_and_actions();
	test_toggles();
	test_weapon_list_shape();
	printf("failures\t%d\n", failures);
	return failures != 0;
}
