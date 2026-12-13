/* Game side of the Leonida v0.6 Weapon Menu. Source of every call below: the v0.6 menu ELF
 * (leonida06-menu.elf, sha256 3c08933d...fb1e76), per-frame function, weapon block .text 0x1867f..0x19069, and
 * the helpers it calls (Ghidra names = vaddr + 0x100000). v0.6 constants are image offsets; the handlers here
 * are runtime addresses (offset + 0x400000) and each one is a registered native in tools/game/native_handlers.tsv.
 *
 * Performed here (pure native paths, slots copied from the v0.6 call sites):
 *   41/1 Max ammo, 41/2 Refill clip, toggle Infinite ammo, toggle No reload.
 * Parachutes share the inventory adapter used by Consumables. */
#include "weapon_effects.h"
#include "consumables_effects.h"
#include "fx.h"
#include "weapon_give.h"
#include "weapon_menu.h"

/* FUN_0015c18a (.text 0x5c18a): 5 slots {ped0, ped1, &hash_out, 0, 0}; the held weapon hash is written through
 * slot 2 (mov [rsi+0x10],rbx ; ... ; mov eax,[rbx]). tsv: 0x717d7e0 _0x465FE2ABC5781BB4, shapes.json 5 slots. */
#define NAT_HELD_WEAPON ((uintptr_t)0x717d7e0)
/* FUN_00168e48 (.text 0x68e8d): 3 slots {ped0, ped1, weapon}; the ammo item is the low dword of the result
 * (mov r12d,[r14]). tsv: 0x7186020 _0xCD94608B80152C74, shapes.json 3 slots + result. */
#define NAT_AMMO_ITEM ((uintptr_t)0x7186020)
/* FUN_00168e48 (.text 0x68eae): 4 slots {ped0, ped1, &max_out, weapon}; the count is written through slot 2
 * (mov [rbx+0x10],r15 ; ... ; mov eax,[r15]). tsv: 0x7177200 _0x85DF36CC23E9EDD3, shapes.json 4 slots. */
#define NAT_AMMO_MAX ((uintptr_t)0x7177200)
/* FUN_00168e48 (.text 0x68eea): 5 slots {ped0, ped1, item, count, 0}. tsv: 0x717a720 _SET_INVENTORY_ITEM_COUNT
 * (Entity ped, Any item, int count); v0.6 passes a fifth slot at both of its call sites (0 here, a hash at
 * .text 0x3919b) and the handler reads slots 0..4 (shapes.json "disassembly span 5"), so 5 is kept. */
#define NAT_SET_ITEM_COUNT ((uintptr_t)0x717a720)
/* .text 0x1894a..0x18962: 2 slots {ped0, ped1}, pending value 2. tsv: 0x717eb00 _0x543FAA0BF5D54848. */
#define NAT_REFILL_CLIP ((uintptr_t)0x717eb00)
/* .text 0x18fbe..0x18fee: 3 slots {ped0, ped1, toggle}; toggle = the row value of "Infinite ammo"
 * (v0.6 row value pointer 0x1582e0, movsxd). tsv: 0x717cbc0 _0xB97496400434A90C, shapes.json 3 slots. */
#define NAT_INFINITE_AMMO ((uintptr_t)0x717cbc0)
/* .text 0x19028..0x19058: 3 slots {ped0, ped1, toggle}; toggle = the row value of "No reload"
 * (v0.6 row value pointer 0x1582e4). tsv: 0x7183800 _0x494358BE0455E1F9, shapes.json 3 slots. */
#define NAT_NO_RELOAD ((uintptr_t)0x7183800)

/* .text 0x18927 / 0x18933: Max ammo is skipped for no weapon and for these two held hashes. */
#define HELD_SKIP_A 0xa2719263u
#define HELD_SKIP_B 0x5595784fu

/* v0.6 refreshes a set toggle when frame % 30 hits its phase (.text 0x18fac: 9, .text 0x19016: 0x15). The v0.6
 * frame counter is not reachable through fx.h, so this module counts its own ticks. */
enum { TOGGLE_PERIOD = 30, INFINITE_PHASE = 9, NO_RELOAD_PHASE = 21 };

static int32_t s_prevInfinite; /* v0.6 0x1582d0: last value sent */
static int32_t s_prevNoReload; /* v0.6 0x1582d4 */
static uint32_t s_tick;

static int32_t request_of(uint8_t action, int32_t arg)
{
	if (action != WEAPON_ACTION_AMMO) return WEAPON_REQ_NONE;
	if (arg == 1) return WEAPON_REQ_MAX_AMMO;
	if (arg == 2) return WEAPON_REQ_REFILL_CLIP;
	return WEAPON_REQ_NONE;
}

static int supported(int32_t request)
{
	return request == WEAPON_REQ_MAX_AMMO || request == WEAPON_REQ_REFILL_CLIP;
}

/* FUN_0015c18a */
static uint32_t held_weapon(FxEntity ped)
{
	uint32_t hash = 0;
	uint64_t out[4] = {0, 0, 0, 0};
	uint64_t a[5] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)&hash, 0, 0};
	fx_native(NAT_HELD_WEAPON, a, 5, out);
	return hash;
}

/* FUN_00168e48(ped, weapon): fill the ammo item of the weapon up to the game's own maximum. */
static void fill_ammo(FxEntity ped, uint32_t weapon)
{
	int32_t max = 0;
	uint32_t item;
	uint64_t out[4] = {0, 0, 0, 0};
	uint64_t a[5] = {ped.slot[0], ped.slot[1], weapon, 0, 0};
	fx_native(NAT_AMMO_ITEM, a, 3, out);
	item = (uint32_t)out[0];
	a[2] = (uint64_t)(uintptr_t)&max;
	a[3] = weapon;
	fx_native(NAT_AMMO_MAX, a, 4, out);
	if (item == 0 || max <= 0) return; /* .text 0x68ec1..0x68ece */
	a[2] = item;
	a[3] = (uint32_t)max;
	a[4] = 0;
	fx_native(NAT_SET_ITEM_COUNT, a, 5, out);
}

/* The consumer of the v0.6 pending word 0x1582dc, .text 0x18900..0x18f95, for the values 1 and 2. */
static void run_request(FxEntity ped, int32_t request)
{
	uint32_t held = held_weapon(ped); /* .text 0x18915, before the value is looked at */
	if (request == WEAPON_REQ_MAX_AMMO) {
		if (held != 0 && held != HELD_SKIP_A && held != HELD_SKIP_B) fill_ammo(ped, held); /* .text 0x18a13 */
	} else {
		uint64_t out[4] = {0, 0, 0, 0};
		uint64_t a[2] = {ped.slot[0], ped.slot[1]};
		fx_native(NAT_REFILL_CLIP, a, 2, out); /* .text 0x18962 */
	}
	fx_sound_ok(); /* .text 0x18f8d: FUN_0015c645(3), the feedback v0.6 queues when it clears the word */
}

static void send_toggle(uintptr_t handler, FxEntity ped, int32_t value)
{
	uint64_t out[4] = {0, 0, 0, 0};
	uint64_t a[3] = {ped.slot[0], ped.slot[1], (uint64_t)(int64_t)value};
	if (handler == NAT_INFINITE_AMMO)
		fx_native(NAT_INFINITE_AMMO, a, 3, out);
	else
		fx_native(NAT_NO_RELOAD, a, 3, out);
}

int weapon_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	FxEntity ped;
	int32_t request;
	if (page < WEAPON_MENU_PAGE || page > WEAPON_GUNMODES_PAGE) return 0;
	request = request_of(action, arg);
	if (!supported(request)) return 0; /* the row stays the request weapon_menu_action() recorded */
	if (!fx_player(&ped)) {
		g_weapon.request = request; /* v0.6 keeps the word until the player lookup works (.text 0x1852d) */
		return 0;
	}
	run_request(ped, request);
	if (g_weapon.request == request) g_weapon.request = WEAPON_REQ_NONE;
	return 1;
}

/* 0x13e60e.c category 3/sub 2 calls 0x19b6b6.c (.text 0x9b6b6..0x9b739).
 * 0x195f54.c (.text 0x96380..0x963ec) checks stock periodically and caps retries at three. */
static void parachute_tick(void)
{
	static unsigned attempts;
	static uintptr_t owner;
	const uint32_t item = UINT32_C(0x02874ce7);
	const int manual = g_weapon.request == WEAPON_REQ_GIVE_PARACHUTE;
	const int automatic = g_weapon.infiniteParachutes;
	if (!automatic) { attempts = 0; owner = 0; }
	if (!manual && !(automatic && s_tick % 60 == 11)) return;
	const uintptr_t inventory = cons_game_inventory();
	if (manual) g_weapon.request = WEAPON_REQ_NONE; /* v0.6 consumes category commands once */
	if (!inventory) {
		if (manual) fx_sound_fail();
		return;
	}
	if (inventory != owner) { owner = inventory; attempts = 0; }
	if ((int32_t)cons_game_have(inventory, item) > 0) {
		attempts = 0;
		if (manual) fx_sound_fail();
		return;
	}
	if (!manual && attempts >= 3) return;
	if (!manual) ++attempts;
	uint32_t invalid;
	const uint32_t txn = cons_game_give(inventory, item, 1, &invalid);
	if (manual) {
		if (txn != invalid) fx_sound_ok();
		else fx_sound_fail();
	}
}

void weapon_effects_tick(void)
{
	FxEntity ped;
	int32_t infinite = g_weapon.infiniteAmmo;
	int32_t noReload = g_weapon.noReload;
	int pending = supported(g_weapon.request);
	++s_tick;
	weapon_give_tick(); /* 53/2 "Type weapon name": OSK -> kWeaponList -> give pair, own request word */
	parachute_tick();
	/* .text 0x1867f..0x18718: nothing pending and nothing to send or undo -> the block is skipped */
	if (!pending && !infinite && !s_prevInfinite && !noReload && !s_prevNoReload) return;
	if (!fx_player(&ped)) return; /* .text 0x18526: FUN_0015c598 failed, everything stays as it is */
	if (pending) {
		int32_t request = g_weapon.request;
		g_weapon.request = WEAPON_REQ_NONE;
		run_request(ped, request);
	}
	/* .text 0x18f95..0x18ff9: send on a change (this is also the undo, value 0) and refresh while set */
	if (infinite != s_prevInfinite || (infinite && s_tick % TOGGLE_PERIOD == INFINITE_PHASE)) {
		send_toggle(NAT_INFINITE_AMMO, ped, infinite);
		s_prevInfinite = infinite;
	}
	/* .text 0x18fff..0x19063 */
	if (noReload != s_prevNoReload || (noReload && s_tick % TOGGLE_PERIOD == NO_RELOAD_PHASE)) {
		send_toggle(NAT_NO_RELOAD, ped, noReload);
		s_prevNoReload = noReload;
	}
}
