/* Self > Stealth & invisibility > "Undetectable", game side. See self_stealth.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF decompilation functions/0x12c0fe.c and the
 * disassembly of FUN_0012c0fe (.text 0x2c0fe..0x30dc9). The dispatcher is menu 0x5b9cf
 * with the FUN_00169ff0 entity wrapper (edi = game image offset, entity by value,
 * rcx = first extra argument, r9 = slots); runtime addresses = image offset + 0x400000,
 * the convention of tools/game/native_handlers.tsv.
 *
 * Per tick, active = Undetectable (0x1510d0) || Invisible (0x1510d4) - the v0.6 row keeps
 * its ownership while either toggle is on (0x2c301..0x2c314):
 *   0x2c368  rising edge: latch 0x1511b0 = 1 (v0.6 also snapshots the status-overlay words
 *            0x14ee38/0x14ee44 into 0x1511b4/b8 and writes 1 over them; those words feed
 *            only the overlay renderer at 0x9f499, which the port does not have)
 *   0x2c339  falling edge: latch = 0, overlay words restored per the snapshots
 *   0x2c39f  active, frame % 30 == 13 and 0x14ee30 == 0:
 *            0x6fb9b40 (tsv: GET_PLAYER_WANTED_LEVEL) {ped} 2 slots; > 0 posts the wanted
 *            request 2 into 0x14ee30 (the "wanted request" of the worklist hint)
 *   0x2c4d5  active, not yet owned or the ped changed: own the ped
 *   0x2c520  0x703d8f0 (tsv: GET_PED_CONFIG_FLAG) {ped, 57} 3 slots; 0x151194 = ~result & 1
 *            (1 = the flag was clear and must be restored on release)
 *   0x2c545  0x6f57b80 (hash 0xD546F23B2B85E973) {0} 1 slot (the rising-edge call of the
 *            ignore family, the same one "Everyone ignores you" sends at v0.6 0xaa77)
 *   0x2c563  0x6fbbd40 (tsv name SET_PLAYER_INVINCIBLE_BUT_HAS_REACTIONS; the ignore-player
 *            call) {ped, 1} 3 slots
 *   0x2c573  active, owned, frame % 30 == 7: re-assert 0x703ee80 (tsv: SET_PED_CONFIG_FLAG)
 *            {ped, 57, 1} 4 slots when the flag was clear, then the ignore call again.
 *            v0.6 gates the re-assert on a raw game call (0x561a70) answering what it
 *            answered at arm time; fx.h has no raw call, so this port re-asserts on phase.
 *   0x2c5e3  active, owned: 0x6f59930 (0 slots), 0x6f58d00 (0 slots) and 0x70337b0 {1}
 *            (1 slot) every tick - the rest of the ignore family (v0.6 0xaa89/0xaa98/0xaab1)
 *   0x2c424  inactive or ped changed, owned: release - 0x703ee80 {owned ped, 57, 0} when the
 *            flag was clear, 0x6fbbd40 {owned ped, 0} (only while "Everyone ignores you" is
 *            off, word 0x14ea64). v0.6 delays the restore until its raw tick call has
 *            changed 301 times since the arm; fx.h has no raw call, so this port restores
 *            at once.
 *   0x2c627  the NPC register, every tick: entries {entity, ped object, handle}; while the
 *            row is active an entry within 40 m (rodata 0xd3950 = 1600.0 square) stays,
 *            everything else gets 0x7064320 (hash 0x9268240B607556B2,
 *            SET_BLOCKING_OF_NON_TEMPORARY_EVENTS) {ped, 0} 3 slots and is dropped
 *   0x2c732  active, frame % 10 == 5, roster under 48 (0x2c7ac): register the peds within
 *            25 m (rodata 0xd39b0 = 625.0 square) from the ped pool and set
 *            SET_BLOCKING_OF_NON_TEMPORARY_EVENTS {ped, 1} on each (0x2c8ed).
 *            v0.6 walks the pool itself and skips its own exclusion list (8 slots at
 *            0x128a20, the menu's own spawned peds) plus a singleton at 0xe4dbcb0; this
 *            port enumerates through fx_nearby_peds (the proven pool scan, excludes only
 *            the player), so menu-spawned peds are blocked too.
 *
 * NOT PORTED YET (the consumer, not this row): the wanted machine that reads v0.6
 * 0x14ee30 (0xdc00..0xe0xx, SET_MAX_WANTED_LEVEL 0x6fbbea0 at 0xdd6c and the wanted-reset
 * path 0xdc57..0xdca3). This module only posts the request, exposed through
 * self_stealth_take_wanted_request().
 */
#include "self_stealth.h"
#include "fx.h"
#include "self_menu.h"

/* ---- handlers (runtime = v0.6 image offset + 0x400000) ---- */
#define H_WANTED_GET 0x6fb9b40u  /* tsv: GET_PLAYER_WANTED_LEVEL(Entity); v0.6 0x2c3c4 */
#define H_FLAG_GET 0x703d8f0u    /* tsv: GET_PED_CONFIG_FLAG(Entity, int); v0.6 0x2c526 */
#define H_FLAG_SET 0x703ee80u    /* tsv: SET_PED_CONFIG_FLAG(Entity, int, BOOL); v0.6 0x2c497/0x2c59f */
#define H_IGNORE_ONCE 0x6f57b80u /* hash 0xD546F23B2B85E973; v0.6 0xaa77/0x2c545; 1 slot {0} */
#define H_IGNORE_PLAYER 0x6fbbd40u /* tsv name SET_PLAYER_INVINCIBLE_BUT_HAS_REACTIONS; v0.6 0xab7f/0x2c563 */
#define H_IGNORE_F1 0x6f59930u   /* hash 0xB1B1B1967B66B052; v0.6 0xaa89/0x2c5e3; 0 slots */
#define H_IGNORE_F2 0x6f58d00u   /* hash 0xAC6DFA7D490B7DAE; v0.6 0xaa98/0x2c5f9; 0 slots */
#define H_IGNORE_F3 0x70337b0u   /* hash 0xBB7A09AC66EE0B5D; v0.6 0xaab1/0x2c616; 1 slot {1} */
#define H_BLOCK_EVENTS 0x7064320u /* hash 0x9268240B607556B2 SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(Ped, BOOL); v0.6 0x2c6f4/0x2c8b7 */

/* ---- v0.6 constants ---- */
#define K_FLAG 57u         /* 0x39, the ped config flag this row owns (0x2c490/0x2c520/0x2c594) */
#define K_ROSTER_MAX 48    /* 0x30, the roster cap (0x2c7ac) */
#define K_REG_RADIUS 25.0f /* rodata 0xd39b0 = 625.0, the square register radius */
#define K_FLUSH_RADIUS 40.0f /* rodata 0xd3950 = 1600.0, the square flush radius */

typedef struct { FxEntity e; } Roster;
static uint32_t s_frame;
static int s_latch;        /* v0.6 0x1511b0 */
static int s_owned;        /* v0.6 0x151190 */
static int s_savedFlag;    /* v0.6 0x151194: 1 = flag 57 was clear and must be restored */
static FxEntity s_ownedPed; /* v0.6 0x1511a0 */
static int32_t s_wantedReq; /* v0.6 0x14ee30, the wanted-machine request */
static FxEntity s_roster[K_ROSTER_MAX];
static int s_rosterCount;  /* v0.6 0x1511bc */

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static void flag_set(FxEntity ped, uint64_t value)
{
	uint64_t args[4] = {ped.slot[0], ped.slot[1], K_FLAG, value}, out[4] = {0, 0, 0, 0};
	fx_native(H_FLAG_SET, args, 4, out);
}

static void ign_player(FxEntity ped, uint64_t value)
{
	uint64_t args[3] = {ped.slot[0], ped.slot[1], value}, out[4] = {0, 0, 0, 0};
	fx_native(H_IGNORE_PLAYER, args, 3, out);
}

static void block_events(FxEntity ped, uint64_t value)
{
	uint64_t args[3] = {ped.slot[0], ped.slot[1], value}, out[4] = {0, 0, 0, 0};
	fx_native(H_BLOCK_EVENTS, args, 3, out);
}

static void roster_drop(int i)
{
	s_roster[i] = s_roster[--s_rosterCount];
}

void self_stealth_tick(void)
{
	++s_frame;
	int active = (g_selfUndetectable != 0) || (g_selfInvisible != 0); /* 0x2c301..0x2c314 */

	if (active && !s_latch) s_latch = 1; /* 0x2c368 */
	else if (!active && s_latch) s_latch = 0; /* 0x2c35f */
	if (!active && !s_owned && !s_rosterCount) return; /* no release or roster flush pending */

	FxEntity ped = {{0, 0}};
	int have_ped = fx_player(&ped);

	/* 0x2c424..0x2c4ce: release when the row went off or the ped changed. */
	if (s_owned && (!active || !have_ped || !same(s_ownedPed, ped))) {
		if (fx_valid(s_ownedPed)) {
			if (s_savedFlag) flag_set(s_ownedPed, 0); /* 0x2c479 */
			if (!g_selfIgnore) ign_player(s_ownedPed, 0); /* 0x2c4a4, word 0x14ea64 gate */
		}
		s_owned = 0;
	}

	if (active && have_ped) {
		/* 0x2c39f..0x2c3d7: the wanted request, once per 30 ticks while the machine is idle. */
		if (s_frame % 30 == 13 && s_wantedReq == 0) {
			uint64_t out[4] = {0, 0, 0, 0};
			fx_native(H_WANTED_GET, ped.slot, 2, out);
			if ((int32_t)out[0] > 0) s_wantedReq = 2;
		}
		/* 0x2c4d5..0x2c56e: arm the ownership on the rising edge or a ped change. */
		if (!s_owned) {
			s_owned = 1;
			s_ownedPed = ped;
			uint64_t get[3] = {ped.slot[0], ped.slot[1], K_FLAG}, out[4] = {0, 0, 0, 0};
			fx_native(H_FLAG_GET, get, 3, out);
			s_savedFlag = !(int)(out[0] & 1u); /* 0x2c536: ~result & 1 */
			uint64_t once[1] = {0};
			fx_native(H_IGNORE_ONCE, once, 1, 0); /* 0x2c545 */
			ign_player(ped, 1); /* 0x2c563 */
		}
		/* 0x2c573..0x2c5de: the flag and the ignore call, re-asserted per 30 ticks. */
		if (s_frame % 30 == 7) {
			if (s_savedFlag) flag_set(ped, 1);
			ign_player(ped, 1);
		}
		/* 0x2c5e3..0x2c622: the rest of the ignore family, every tick. */
		uint64_t void_out[4] = {0, 0, 0, 0}, zero[1] = {0}, one[1] = {1};
		fx_native(H_IGNORE_F1, zero, 0, void_out);
		fx_native(H_IGNORE_F2, zero, 0, void_out);
		fx_native(H_IGNORE_F3, one, 1, void_out);
	}

	/* 0x2c627..0x2c731: the register flush, every tick. Entries of an active row stay
	 * within 40 m of the player; everything else is unblocked and dropped. */
	FxVec3 pp = {0, 0, 0};
	int have_pos = have_ped && fx_coords(ped, &pp);
	int i = 0;
	while (i < s_rosterCount) {
		FxEntity e = s_roster[i];
		if (!fx_valid(e)) { roster_drop(i); continue; }
		FxVec3 ep;
		if (active && have_pos && fx_coords(e, &ep)) {
			float dx = ep.x - pp.x, dy = ep.y - pp.y;
			if (dx * dx + dy * dy < K_FLUSH_RADIUS * K_FLUSH_RADIUS) { ++i; continue; }
		}
		block_events(e, 0);
		roster_drop(i);
	}

	/* 0x2c732..0x2c8f5: the register scan, active rows only, every 10th tick (phase 5). */
	if (active && have_ped && s_frame % 10 == 5 && s_rosterCount < K_ROSTER_MAX) {
		FxEntity found[K_ROSTER_MAX];
		int n = fx_nearby_peds(K_REG_RADIUS, found, K_ROSTER_MAX - s_rosterCount);
		for (int j = 0; j < n; ++j) {
			int dup = 0;
			for (int k = 0; k < s_rosterCount && !dup; ++k) dup = same(s_roster[k], found[j]);
			if (dup) continue;
			s_roster[s_rosterCount++] = found[j];
			block_events(found[j], 1);
		}
	}
}

int32_t self_stealth_take_wanted_request(void)
{
	int32_t value = s_wantedReq;
	s_wantedReq = 0;
	return value;
}

#ifdef SELF_STEALTH_TEST
void self_stealth_reset(void)
{
	static const FxEntity none;
	s_frame = 0;
	s_latch = s_owned = s_savedFlag = 0;
	s_ownedPed = none;
	s_wantedReq = 0;
	s_rosterCount = 0;
	for (int i = 0; i < K_ROSTER_MAX; ++i) s_roster[i] = none;
}
#endif
