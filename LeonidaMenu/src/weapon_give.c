/* Game side of the Weapon Menu "Type weapon name" row (action 53, arg 2): the accepted OSK text becomes a
 * weapon hash and the weapon is given to the player. Freestanding, script context (weapon_effects_tick).
 *
 * Name lane: v0.6 opens prompt id 2 ("Weapon name") through the dispatcher at .text 0x1cc27 and its
 * open_osk 0x6662a; the typed text is hashed with FUN_001669bf plus the finalizer at .text 0x11d65c and
 * compared against the weapon list (.rodata 0xef550, this port's kWeaponList). A text that hits no entry is
 * refused. Hex input is accepted as the hash itself, the lane the Spooner browser uses for typed models.
 * Give lane: the proven pair of the v0.6 equipment flow (leonida06-menu.elf 0x2fe12..0x2feba), the same
 * lanes bodyguard_effects.c runs for guards - readiness poll, then exactly one give.
 *   READY 0x71791b0  tsv:3092 _0x770BD74372134FD0, 5 slots {ped0, ped1, weapon, 0, 0} -> BOOL
 *   GIVE  0x717ebc0  tsv:4396 _0xAB6883F352096D4D, 8 slots {ped0, ped1, weapon, 1, 0, 0, 1, 0}
 * (give slots 3..6 are the constants at v0.6 .rodata 0xd3cc0). The registered give-shaped
 * 0x7180790 _0x0C193C41D7E53FD3 ("Entity ped, Hash weapon, BOOL p2", unnamed, no proven call site) stays
 * the fallback if a console pass ever shows the pair refusing the player ped. */
#include "weapon_give.h"
#include "fx.h"
#include "osk.h"
#include "weapon_effects.h"
#include "weapon_menu.h"

#define WG_N_WEAPON_READY ((uintptr_t)0x71791b0)
#define WG_N_WEAPON_GIVE ((uintptr_t)0x717ebc0)

enum { WG_GIVE_PHASE = 15, WG_STALL_MAX = 600, WG_NAME_CAP = 39 }; /* phase/bound as bodyguard, 39 = OSK name cap */

static int s_typing;  /* the keyboard is ours */
static int s_giving;  /* weapon resolved, waiting for readiness */
static FxEntity s_ped;
static uint32_t s_weapon;
static unsigned s_ticks;

uint32_t weapon_give_name_hash(const char* text)
{
	uint32_t h = 0;
	if (!text) return 0;
	for (; *text; ++text) {
		uint32_t b = (uint8_t)*text;
		uint32_t v = (uint8_t)(b + 0xbf) > 0x19 ? b : b + 0x20; /* 'A'..'Z' -> lower case, as FUN_001669bf */
		h = (h + v) * 0x401u;
		h ^= h >> 6;
	}
	uint32_t h9 = h * 9u;
	return ((h9 >> 11) ^ h9) * 0x8001u;
}

static int hex_hash(const char* s, uint32_t* out)
{
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
	if (!*s) return 0;
	uint32_t v = 0;
	for (; *s; ++s) {
		uint32_t c = (uint8_t)*s, d;
		if (c >= '0' && c <= '9') d = c - '0';
		else {
			c |= 0x20;
			if (c < 'a' || c > 'f') return 0; /* a name, not a hash */
			d = c - 'a' + 10;
		}
		if (v > 0x0fffffffu) return 0; /* wider than 32 bits: a name */
		v = v * 16u + d;
	}
	*out = v;
	return 1;
}

static int list_index(uint32_t hash)
{
	if (!hash) return -1;
	for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i)
		if (kWeaponList[i].hash == hash) return (int)i;
	return -1;
}

int weapon_give_by_name(const char* text)
{
	uint32_t hash;
	if (!text || !*text) return -1;
	if (hex_hash(text, &hash)) return list_index(hash);
	return list_index(weapon_give_name_hash(text));
}

int weapon_give_begin(void)
{
	if (s_typing || s_giving) return 0;
	if (ol_osk_state_value() == 0) return 0; /* a dialog is already open (ours is caught by s_typing) */
	if (!ol_osk_open("Weapon name", 0)) return 0;
	s_typing = 1;
	return 1;
}

static void resolve(char* text)
{
	while (*text == ' ') ++text;
	unsigned end = 0;
	while (end < WG_NAME_CAP && text[end]) ++end;
	while (end && text[end - 1] == ' ') --end;
	text[end] = 0;
	int index = weapon_give_by_name(text);
	if (index < 0) {
		fx_sound_fail();
		return;
	}
	FxEntity ped;
	if (!fx_player(&ped)) { /* no ped, nothing kept pending: the text is consumed like any typed input */
		fx_sound_fail();
		return;
	}
	s_ped = ped;
	s_weapon = kWeaponList[index].hash;
	s_ticks = 0;
	s_giving = 1;
}

void weapon_give_tick(void)
{
	/* v0.6 keeps the prompt id until the dispatcher runs it (.text 0x1cc27); the dialog goes out as soon
	 * as the game's keyboard is free, and only then is the request word consumed. */
	if (!s_typing && !s_giving && g_weapon.request == WEAPON_REQ_TYPE_NAME && weapon_give_begin())
		g_weapon.request = WEAPON_REQ_NONE;
	if (s_typing) {
		char text[160];
		int result = ol_osk_poll(text, sizeof text);
		if (!result) return;
		s_typing = 0;
		if (result != 1) return; /* closed without text: nothing to resolve, no sound */
		resolve(text);
	}
	if (!s_giving) return;
	/* 0x2fe12..0x2feba: poll every 15 ticks, give exactly once, bound the wait. */
	if (s_ticks >= WG_STALL_MAX) {
		s_giving = 0;
		fx_sound_fail();
		return;
	}
	if (s_ticks++ % WG_GIVE_PHASE) return;
	uint64_t a[8] = {s_ped.slot[0], s_ped.slot[1], s_weapon, 0, 0, 0, 0, 0};
	uint64_t out[4] = {0};
	fx_native(WG_N_WEAPON_READY, a, 5, out);
	if (!(out[0] & 1u)) return;
	a[3] = a[6] = 1;
	fx_native(WG_N_WEAPON_GIVE, a, 8, 0);
	s_giving = 0;
	fx_sound_ok();
}

int weapon_give_keyboard_busy(void) { return s_typing; }

#ifdef WEAPON_GIVE_TEST
void weapon_give_reset(void)
{
	s_typing = s_giving = 0;
	s_weapon = 0;
	s_ticks = 0;
	s_ped = (FxEntity){{0, 0}};
}
#endif
