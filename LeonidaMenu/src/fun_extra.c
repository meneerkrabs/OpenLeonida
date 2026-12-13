/* Additional Fun effects for PPSA38500 01.002.001. v0.6 call sites below are
 * ELF VMAs; native constants are runtime handler addresses. */
#include "fun_extra.h"
#include "fun_menu.h"
#include "fx.h"
#include "spawn_moving.h"

#define H_IN_VEHICLE 0x6eeeb50u /* TSV 5942; FUN_00130dca 0x324c9 (ped, false), 3 slots */
#define H_SKIP_VEH   0x719f040u /* TSV 1839; FUN_00130dca 0x324ec, zero slots */
#define H_SKIP_PED   0x707c390u /* TSV 5682; FUN_00130dca line 960, see fw_ctx_more in fun_effects.c */
#define H_IS_VEH     0x6f5edb0u /* TSV 4122, IS_ENTITY_A_VEHICLE (Entity), 2 slots */
#define H_POP        0x6f68f00u /* TSV 1919, GET_ENTITY_POPULATION_TYPE (Entity), 2 slots */
#define H_SEAT       0x71a74c0u /* TSV 24, GET_PED_IN_VEHICLE_SEAT (Entity, int), 3 slots */
#define H_MODEL      0x705c570u /* FUN_00130dca 0x3287c, same query as existing fun_ped_effects.c */
#define H_VEH_BOOM   0x7192a70u /* TSV 539; FUN_00130dca mode 6, 0x32b0d..0x32b3b: 6 slots */
#define H_BLAST      0x6f55d00u /* TSV 5121; 8 slots: FUN_0016c95b 0x6c9ad, FUN_00168a26 0x68a70 */
#define H_LAUNCH_POS 0x6f753e0u /* TSV 4210; FUN_0015e809 0x5e851 (Entity, Vector3, 1e9f, 0, 0, 0), 8 */
#define H_LAUNCH_CHK 0x70374d0u /* TSV 4307; FUN_00130dca 0x32fa5, 2 slots, result bit 0 */
#define H_WAKE       0x708f5f0u /* TSV 399; FUN_0016c56f 0x6c5ac, 2 slots */
#define H_VELOCITY   0x6f61490u /* TSV 3742; FUN_0016c56f 0x6c5de, 4 slots */

#define LIMIT 32
static int32_t pending;
static int active, total, next, changed, both, looping, previous, quiet;
static uint32_t frame, started, last_loop, drunk_next;
static int drunk_scheduled;
static FxEntity list[LIMIT];
static struct { FxEntity ped; float height; uint32_t at; } launched[LIMIT];
static uint32_t rng = 0x9e3779b9u; /* .data 0x118ff0, FUN_00164185 */

static unsigned draw(unsigned n)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng % n;
}

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static uint32_t scalar(uintptr_t handler, FxEntity e)
{
	uint64_t out[4];
	fx_native(handler, e.slot, 2, out); /* Entity query, slots as cited at handler definitions */
	return (uint32_t)out[0];
}

static FxEntity entity(uintptr_t handler, const uint64_t* args, int slots)
{
	uint64_t out[4];
	fx_native(handler, args, slots, out); /* Entity result in first two slots */
	return (FxEntity){{out[0], out[1]}};
}

/* Same substitutes for the raw pool/seat filters as fw_vehicle_ok(). The
 * original FUN_00161f06 accepts population bits 1..5, which the game maps
 * to population types 1,3,4,5,6 (eboot table at image 0x9e278d8). */
static int ambient(FxEntity e)
{
	uint32_t t = scalar(H_POP, e);
	return t == 1 || (t >= 3 && t <= 6);
}

static FxEntity in_vehicle(FxEntity ped)
{
	const uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
	return entity(H_IN_VEHICLE, args, 3);
}

static int vehicle_ok(FxEntity veh, FxEntity player, FxEntity own, FxEntity skip_veh, FxEntity skip_ped)
{
	if (same(veh, own) || same(veh, skip_veh) || !scalar(H_IS_VEH, veh) || !ambient(veh)) return 0;
	for (int seat = -1; seat < 15; ++seat) {
		const uint64_t args[] = {veh.slot[0], veh.slot[1], (uint32_t)seat};
		FxEntity occupant = entity(H_SEAT, args, 3);
		if (fx_valid(occupant) && (same(occupant, player) || same(occupant, skip_ped) || !ambient(occupant)))
			return 0;
	}
	return 1;
}

int fun_extra_action(int32_t page, uint8_t action, int32_t arg)
{
	if (action != 45 || !((page == FUN_MENU_NEARBY_PAGE && (arg == 7 || arg == 8 || arg == 10)) ||
	                      (page == FUN_MENU_INSANITY_PAGE && arg == 15))) return 0;
	int32_t empty = 0;
	return __atomic_compare_exchange_n(&pending, &empty, arg, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

static int ped_ok(FxEntity ped, FxEntity player, FxEntity skip)
{
	if (same(ped, player) || same(ped, skip) || fx_valid(in_vehicle(ped))) return 0;
	uint32_t model = scalar(H_MODEL, ped);
	return model && model != 0x6f0783f5u && ambient(ped); /* v0.6 0x3287c..0x328c1 */
}

static void velocity(FxEntity e, float x, float y, float z)
{
	const uint64_t args[] = {e.slot[0], e.slot[1], fx_xy(x, y), fx_float(z)};
	fx_native(H_WAKE, e.slot, 2, 0); /* 0x6c5ac */
	fx_native(H_VELOCITY, args, 4, 0); /* 0x6c5de */
}

static int launch_ped(FxEntity ped, const FxVec3* center)
{
	int i = 0;
	for (; i < LIMIT; ++i) {
		if (same(ped, launched[i].ped)) return 0;
	}
	for (i = 0; i < LIMIT && fx_valid(launched[i].ped); ++i) {}
	if (i == LIMIT) return 0;
	/* Mode 3 -> 0x32b85..0x32c44. Single arg 7 uses the player XY with
	 * jitter; a combined run (arg 15 or loop) uses player XY without jitter. */
	float x = center->x, y = center->y;
	if (!both) {
		x += (float)draw(9) - 4.0f;
		y += (float)draw(9) - 4.0f;
	}
	float z = center->z + (both ? 60.0f : 30.0f) + (float)(changed % 8) * (both ? 3.0f : 2.0f);
	const uint64_t args[] = {ped.slot[0], ped.slot[1], fx_xy(x, y), fx_float(z), fx_float(1e9f), 0, 0, 0};
	fx_native(H_LAUNCH_POS, args, 8, 0); /* 0x32c44 -> FUN_0015e809, 0x5e851 */
	launched[i].ped = ped;
	launched[i].height = z;
	launched[i].at = frame;
	return 1;
}

static void launch_followup(void)
{
	/* 0x32eed..0x33026: initial pulse at age 1, recheck at 30 and 60,
	 * expiring at >60. Rechecks share a two-pulse budget. */
	for (int i = 0, budget = 2; i < LIMIT && budget; ++i) {
		FxEntity ped = launched[i].ped;
		if (!fx_valid(ped)) continue;
		uint32_t age = frame - launched[i].at;
		if (age > 60) { launched[i].ped = (FxEntity){{0, 0}}; continue; }
		if (age != 1 && age != 30 && age != 60) continue;
		FxVec3 at;
		if (!scalar(H_MODEL, ped) || !fx_coords(ped, &at)) {
			launched[i].ped = (FxEntity){{0, 0}};
			continue;
		}
		if (age != 1 && (at.z < launched[i].height - 3.0f || (scalar(H_LAUNCH_CHK, ped) & 1u))) continue;
		const uint64_t args[] = {fx_xy(at.x + 0.6f, at.y), fx_float(at.z - 1.0f), 10, 0, 0, 0, 1, 0};
		fx_native(H_BLAST, args, 8, 0); /* 0x32ff2 -> FUN_00168a26 */
		velocity(ped, 0.0f, 0.0f, -4.0f); /* 0x3300d -> FUN_0016c56f */
		--budget;
	}
}

static int knock_down(FxEntity ped, const FxVec3* center)
{
	FxVec3 at;
	if (!fx_coords(ped, &at)) return 0;
	/* Mode 4 -> index 1 of 0xd4ff0 -> 0x32c9c..0x32cf5. The blast goes
	 * 0.8 m toward the player horizontally, with 0.01 in the denominator,
	 * and 1 m below the ped (.rodata 0xd3708/0xd3858/0xd36fc).
	 * FUN_00168a26: type 10 (.rodata 0xd39d4), invisible, zero shake. */
	float dx = at.x - center->x, dy = at.y - center->y;
	float d = __builtin_sqrtf(dx * dx + dy * dy) + 0.01f;
	const uint64_t args[] = {fx_xy(at.x - 0.8f * dx / d, at.y - 0.8f * dy / d),
	                         fx_float(at.z - 1.0f), 10, 0, 0, 0, 1, 0};
	fx_native(H_BLAST, args, 8, 0); /* 0x32cf5 -> 0x68a70 */
	return 1;
}

static void finish(void)
{
	if (!quiet) {
		if (changed || previous) fx_sound_ok(); else fx_sound_fail();
	}
	active = both = looping = previous = quiet = 0;
}

static void scan(void)
{
	/* FUN_00130dca 0x32513..0x3256f: modes 3/7 -> 300 m, 4 -> 150, 6 -> 100. */
	float cap = active == 10 ? 100.0f : active == 8 ? 150.0f : 300.0f;
	float radius = (float)g_funNearbyRadius;
	if (radius > cap) radius = cap;
	if (radius < 0.0f) radius = 0.0f;
	total = (active == 10 || active == 15) ? fx_nearby_vehicles(radius, list, LIMIT) : fx_nearby_peds(radius, list, LIMIT);
	next = changed = 0;
	started = frame;
}

static void next_stage(void)
{
	if (active != 15) { finish(); return; }
	/* Arg 15 starts mode 7 and then schedules mode 3 (0x31405, 0x32e8b). */
	previous = changed;
	active = 7;
	scan();
}

static void commands(FxEntity player, const FxVec3* center)
{
	if (!active) {
		active = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
		/* 0x3141a: loop starts the same combined sequence after >90 ticks. */
		if (!active && g_funLaunchLoop && frame - last_loop > 90u) {
			active = 15;
			last_loop = frame;
			looping = quiet = 1;
		}
		if (!active) return;
		both = active == 15;
		scan();
	}
	/* v0.6 0x3258c (8 in mode 6) and 0x32e36 (600-tick timeout).
	 * Scan at most four candidates per tick, with at most two changed. */
	int limit = active == 10 ? 8 : LIMIT;
	if (next >= total || frame - started > 600u) { next_stage(); return; }
	int vehicle = active == 10 || active == 15;
	FxEntity own = {{0, 0}}, skip_veh = {{0, 0}};
	const uint64_t unused[] = {0};
	if (vehicle) {
		own = in_vehicle(player);
		skip_veh = entity(H_SKIP_VEH, 0, 0); /* 0x324ec */
	}
	FxEntity skip_ped = entity(H_SKIP_PED, unused, 1); /* same as fw_ctx_more */
	for (int look = 0, budget = 2; next < total && changed < limit && look < 4 && budget; ++look) {
		FxEntity e = list[next++];
		if (!fx_valid(e)) continue;
		if (vehicle) {
			if (!vehicle_ok(e, player, own, skip_veh, skip_ped)) continue;
			if (active == 10) {
				/* 0x32b29 loads the raw dword 1 from .rodata 0xd38b4; vmovups zeroes the rest. */
				const uint64_t args[] = {e.slot[0], e.slot[1], 1, 0, 0, 0};
				fx_native(H_VEH_BOOM, args, 6, 0); /* 0x32b3b -> 0x3297d */
			} else {
				/* Combined v0.6 mode 7, 0x32cff..0x32d85: 45 + rand(20) on Z. */
				float x = (float)draw(9) - 4.0f;
				float y = (float)draw(9) - 4.0f;
				float z = (float)draw(20) + 45.0f;
				velocity(e, x, y, z);
			}
		} else if (!ped_ok(e, player, skip_ped) ||
		           !(active == 7 ? launch_ped(e, center) : knock_down(e, center))) {
			continue;
		}
		++changed;
		--budget;
	}
	if (next >= total || changed >= limit) next_stage();
}

/* v0.6 0x16c8b8.c @ 0x6c8b8: eight attempts in 100 < d^2 <= 10000. */
static FxVec3 random_direction(void)
{
	for (int i = 0; i < 8; ++i) {
		float dx = (float)draw(201) - 100.0f;
		float dy = (float)draw(201) - 100.0f;
		float d2 = dx * dx + dy * dy;
		if (!(d2 > 100.0f && d2 <= 10000.0f)) continue;
		float d = __builtin_sqrtf(d2);
		return (FxVec3){dx / d, dy / d, 0.0f};
	}
	return (FxVec3){1.0f, 0.0f, 0.0f};
}

/* v0.6 0x130dca.c @ 0x33702 and 0x168a26.c @ 0x68a70: invisible,
 * zero-damage stumble only on foot. .rodata 0xd3a50/0xd36fc: +0.7 XY/-1 Z. */
static void drunk_stumble(FxEntity player, const FxVec3* center)
{
	FxVec3 dir = random_direction();
	if (!fx_valid(in_vehicle(player))) {
		const uint64_t args[] = {
			fx_xy(center->x + 0.7f * dir.x, center->y + 0.7f * dir.y),
			fx_float(center->z - 1.0f), 10, 0, 0, 0, 1, 0
		};
		fx_native(H_BLAST, args, 8, 0);
	}
	drunk_next = frame + 180u + draw(120);
	drunk_scheduled = 1;
}

static void fireworks(const FxVec3* center)
{
	/* FUN_00130dca 0x337a7..0x33845: frame % 12 == 6. */
	FxVec3 dir = random_direction();
	float range = 30.0f + (float)draw(50);
	float z = center->z + 25.0f + (float)draw(20);
	const uint64_t args[] = {fx_xy(center->x + range * dir.x, center->y + range * dir.y), fx_float(z),
	                         0x15, 0, 0, 1, 0, 0};
	fx_native(H_BLAST, args, 8, 0); /* 0x33845 -> FUN_0016c95b, 0x6c9ad */
}

static uint32_t meteor_next; /* eerstvolgende meteoor, 20 ticks na de vorige */

/* Meteor shower: de v0.6-kaart (.text 0x33700..0x33845) laat om de 20 ticks een blok boven de
 * speler vallen. De wachtrijconsument van v0.6 is spelcode en niet in deze port; daarom gaat het
 * via spawn_moving_meteor: de bewezen Spooner-creator, daarna SET_ENTITY_VELOCITY. De vier
 * model-hashes staan in spawn_moving.h, letterlijk uit de ELF. */
static void meteor_shower(const FxVec3* center)
{
	if (meteor_next != 0 && (int32_t)(frame - meteor_next) < 0) return;
	FxVec3 dir = random_direction();
	float range = 30.0f + (float)draw(60);
	float pos[3] = {
		center->x + range * dir.x,
		center->y + range * dir.y,
		center->z + 45.0f + (float)draw(30),
	};
	float aanloop[3] = {-dir.x * 0.6f, -dir.y * 0.6f, -1.0f};
	(void)spawn_moving_meteor(pos, aanloop, 40.0f + (float)draw(30));
	meteor_next = frame + 20u;
}

/* Money rain: frame % 45 == 0, speler + (r1, r2) + (-5, -5), z + 12, snelheid (0,0,-1).
 * De twee trekkingen zijn in v0.6 FUN_00164185(11); hier doet draw(11) hetzelfde werk
 * (0..10, dus het bereik is een tikje smaller; zie de notitie in de tabelregel). */
static void money_rain(const FxVec3* center)
{
	if (frame % 45u != 0u) return;
	float r1 = (float)draw(11);
	float r2 = (float)draw(11);
	float p[3] = {center->x, center->y, center->z};
	(void)spawn_moving_money(p, r1, r2, SPAWN_MOVING_MONEY_CASH_MAX); /* de v0.6-slider 0x11902c staat standaard op 10000 */
}

void fun_extra_tick(void)
{
	++frame;
	int fire = g_funFireworks && frame % 12u == 6u;
	if (looping && !g_funLaunchLoop) finish(); /* no new launches after the Off edge */
	launch_followup(); /* Finish the launch of peds already moved; no permanent state to revert. */
	int due = g_funLaunchLoop && frame - last_loop > 90u;
	int stumble = g_funDrunkMode && (!drunk_scheduled || (int32_t)(frame - drunk_next) >= 0);
	/* Meteor en money rain hebben geen eigen wachtrij: zonder deze twee regels komt de tick hier
	 * nooit langs en gebeurt er niets, ook al staat de rij aan. */
	int meteor = g_funMeteorShower != 0;
	int money = g_funMoneyRain != 0;
	if (!fire && !active && !due && !stumble && !meteor && !money &&
	    !__atomic_load_n(&pending, __ATOMIC_ACQUIRE)) return;
	FxEntity player;
	FxVec3 center;
	if (!fx_player(&player) || !fx_coords(player, &center)) {
		if (__atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL) || active) {
			changed = 0;
			finish();
		}
		return;
	}
	commands(player, &center);
	if (stumble) drunk_stumble(player, &center);
	if (fire) fireworks(&center); /* Off stops new blasts; no persistent entity is created. */
	if (g_funMeteorShower) meteor_shower(&center);
	if (g_funMoneyRain) money_rain(&center);
}

void fun_extra_reset(void)
{
	__atomic_store_n(&pending, 0, __ATOMIC_RELAXED);
	active = total = next = changed = both = looping = previous = quiet = 0;
	frame = started = last_loop = drunk_next = 0;
	drunk_scheduled = 0;
	for (int i = 0; i < LIMIT; ++i) launched[i].ped = (FxEntity){{0, 0}};
	rng = 0x9e3779b9u;
}
