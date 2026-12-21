/* Self pages: the game side (see self_effects.h).
 *
 * EVIDENCE RULE. Nothing here is taken from GTA V knowledge or from a parameter name alone.
 * Every native below uses a cited handler and slot layout from Leonida v0.6; adaptations
 * are documented by the caller. "v0.6 0x<menu vaddr>" is a menu address (0x50..0x2355f is
 * disassembly; the rest is also in v06-decomp/functions/0x1<vaddr>.c). v0.6 stores image
 * offsets; the constants here are runtime addresses (offset + 0x400000), the convention of
 * tools/game/native_handlers.tsv ("tsv").
 *
 * The tsv-named natives SET_ENTITY_HEALTH 0x703d550, GET_PED_MAX_HEALTH 0x703dd00,
 * FREEZE_ENTITY_POSITION 0x6f721a0, SET_ENTITY_VISIBLE 0x6f70e60 and CLONE_PED 0x7056230 have
 * no call site in the v0.6 code: neither the image offset nor the runtime constant occurs as an
 * immediate in the disassembly of its .text (its data sections were not searched). Their
 * argument values can therefore not be confirmed there and they are not used. v0.6 does the
 * same jobs through the handlers below, and those are what this file calls.
 *
 * Wrapper shapes seen in v0.6 and mirrored by ped2()/ped3()/ped4():
 *   FUN_0015c160(h, args, n)            n slots, returns result slot 0
 *   FUN_0019a0df(h, &ped, a2, a3, n)    {ped0, ped1, a2, a3, 0}, n slots, returns result slot 0
 *   FUN_00169ff0(h, p0, p1, a2, a3, n)  the same with the entity passed by value
 *
 * Names: a handler that the tsv only knows by hash gets a local name after the v0.6 menu row it
 * serves (H_BREATH, H_CAN_RAGDOLL, ...). Those names are labels of this file, not game names;
 * the hash is given next to each.
 *
 * Frame phases: v0.6 spreads its periodic refreshes over a frame counter (0x11a348) with
 * "counter % N == k" tests. s_frame plays that role with the same N and k.
 * v0.6 keeps a "60 fps" word (0x14ea28) that doubles a few tick counts; this port uses the
 * 30 fps values (word == 0). */
#include "self_effects.h"
#include "self_menu.h"
#include "self_stance.h"

/* ---- handlers (runtime). "tsv:" = named in native_handlers.tsv with these parameters. ---- */
#define H_VEHICLE_PED_IS_IN 0x6eeeb50u /* tsv: GET_VEHICLE_PED_IS_IN(Entity ped, BOOL includeLast) -> Entity; 3 slots, v0.6 0xa2da */
#define H_ENTITY_INVINCIBLE 0x6f63a70u /* tsv: SET_ENTITY_INVINCIBLE(Entity, BOOL); 3 slots, v0.6 FUN_00167753 */
#define H_CAN_BE_DAMAGED 0x6f65820u    /* tsv: SET_ENTITY_CAN_BE_DAMAGED(Entity, BOOL); 3 slots, v0.6 0x9689 / 0x97ca */
#define H_GET_CAN_BE_DAMAGED 0x6f64fb0u /* hash 0x0D0FFA028A20618C; 2 slots, bool result, v0.6 0x96fe / 0x97b1 */
#define H_GOD_GET 0x6f5df30u           /* hash 0x05EF7715930F2528; 2 slots, byte result, v0.6 0x96ee / 0x9771 */
#define H_GOD_SET 0x6f5ea90u           /* hash 0x9076F4470511F663; 4 slots {ped, value, 0}, v0.6 0x966f / 0x9797 */
#define H_GOD_SEAT 0x6ef5060u          /* hash 0xE4B883B7859ACA96; 3 slots {ped, bool}, v0.6 FUN_00167753 and FUN_0019c12f (meaning unknown: God mode and Seatbelt both set it) */
#define H_DAMAGE_SCALE 0x70554a0u      /* hash 0x3E81CFC1C0233E07; 4 slots {ped, id, float}, v0.6 FUN_00167753 / 0x9929 / 0x99a8 */
#define H_CAN_RAGDOLL 0x703ed40u       /* hash 0xA95AB1D54ED7C88F; 3 slots {ped, bool}, v0.6 0x9820 (0) / 0x9877 (1) */
#define H_PED_STATE 0x70406b0u         /* hash 0x7B4746AD264EF619; 2 slots, int result (5 = dead branch), v0.6 0x9a4b / 0x9aa2 */
#define H_STATE5_CALL 0x7037670u       /* hash 0x74639FCA8E43717C; 2 slots, v0.6 0x9a65 (only when the state is 5) */
#define H_MAX_HEALTH 0x703c8e0u        /* hash 0x17CDB10CB8FF5BE9; 2 slots, int result, v0.6 0x9ab2 / 0x3f047 */
#define H_GET_HEALTH 0x6f5d3f0u        /* hash 0x158C3F087DC97878; 2 slots, int result, v0.6 0x9ac5 */
#define H_SET_HEALTH 0x6f5e690u        /* hash 0x742054EA53D89812; 7 slots {ped, int health, 0,0,0,0}, v0.6 0x9b07 / 0x3f8e9 / 0x2cd78 */
#define H_STAMINA 0x7041890u           /* tsv: SET_PED_STAMINA_FULL_FRACTION(Entity ped, float); 3 slots, v0.6 0x9b71 */
#define H_BREATH 0x70534c0u            /* hash 0xD7261ADD945BD73A; 3 slots {ped, float}, v0.6 0xa9c0 (100000.0) / 0xaa45 (-1.0) */
#define H_CLEAN_A 0x7043c40u           /* hash 0x5A5BA7E8701DD98A; 2 slots, v0.6 0xa018 and 0x3edea (Clear blood) */
#define H_CLEAN_B 0x7055e90u           /* hash 0x1033B5D5ADC38651; 4 slots {ped, 0x11, 0}, v0.6 0xa02b */
#define H_CLEAN_C 0x703c290u           /* hash 0x597BAD5A9A7A26AA; 2 slots, v0.6 0xa038 */
#define H_CLEAN_D 0x703c380u           /* hash 0x255BC181638DF889; 2 slots, v0.6 0xa048 and 0x40895 (wetness off) */
#define H_CLEAN_SWEAT 0x70380a0u       /* hash 0xEBD9415696ACCF5C; 2 slots, v0.6 0xa06c (skipped while sweat is locked) */
#define H_SWEAT_GET 0x7035b10u         /* hash 0x3EBFABE9D5A7677E; 2 slots, float result, v0.6 0xa1d4 */
#define H_SWEAT_SET 0x7036ad0u         /* hash 0xA69C82E0D84FBFA0; 3 slots {ped, float}, v0.6 0xa28e (value) / 0xa1a4 (-1.0) */
#define H_WET_LEVEL 0x70464e0u         /* hash 0x2DA8E55FBB349BB8; 3 slots {ped, float}, v0.6 0x40867 */
#define H_WET_ON 0x7046390u            /* hash 0x8F175D3406300A44; 3 slots {ped, 1.0f}, v0.6 0x40879 */
#define H_ARMOUR_GET 0x704b4a0u        /* hash 0x9B2B5774602469A3; 3 slots {ped, slot}, float result, v0.6 0xabe2 */
#define H_ARMOUR_SET 0x7043ac0u        /* hash 0xC3357AF4A6E5DEC9; 4 slots {ped, float, slot}, v0.6 0xac13 */
#define H_TIME_SCALE 0x6fc4840u        /* tsv: _0xAF7AB7A9697D509F(float level); 1 slot, v0.6 0xaccd */
#define H_FREEZE 0x6f641e0u            /* hash 0x294E68AB82610485; 3 slots {ped, bool}, v0.6 0x3fea7 (1) / 0x3fe4c (0) */
#define H_GET_CONFIG_FLAG 0x703d8f0u   /* tsv: GET_PED_CONFIG_FLAG(Entity ped, int flagId); 3 slots, v0.6 0x9c152 */
#define H_SET_CONFIG_FLAG 0x703ee80u   /* tsv: SET_PED_CONFIG_FLAG(Entity ped, int flagId, BOOL); 4 slots, v0.6 0x9c1a5 */
#define H_THIN_BODY 0x703a100u         /* hash 0x137CC21DC9B20A99; 4 slots {ped, float, bool}, v0.6 0x9c1d8 */
#define H_MUTE_PAIN 0x6ed03a0u         /* hash 0x6BF04F17565BE3E1; 3 slots {ped, bool}, v0.6 0x9c1f3 */
#define H_IN_ACTION_MODE 0x70480b0u    /* hash 0x2F7A08BAFF18CB97; 2 slots, bool result, v0.6 0x9c285 */
#define H_ACTION_MODE 0x704cdc0u       /* hash 0x1F04AC9828A5330A; 4 slots {ped, bool, 0xffffffff}, v0.6 0x9c2a6 */
#define H_IGNORE_ONCE 0x6f57b80u       /* hash 0xD546F23B2B85E973; 1 slot {0}, v0.6 0xaa77 */
#define H_IGNORE_F1 0x6f59930u         /* hash 0xB1B1B1967B66B052; 0 slots, v0.6 0xaa89 */
#define H_IGNORE_F2 0x6f58d00u         /* hash 0xAC6DFA7D490B7DAE; 0 slots, v0.6 0xaa98 */
#define H_IGNORE_F3 0x70337b0u         /* hash 0xBB7A09AC66EE0B5D; 1 slot {1}, v0.6 0xaab1 */
#define H_IGNORE_PLAYER 0x6fbbd40u     /* tsv name SET_PLAYER_INVINCIBLE_BUT_HAS_REACTIONS(Entity ped, BOOL); 3 slots, v0.6 0xab7f (1) / 0xab4c (0) */
#define H_ALPHA_SET 0x6f5ca20u         /* hash 0xE2618458F20896D4; 4 slots {ped, 0..255, 0}, v0.6 0x2c2c2 and 0x40a2b */
#define H_ALPHA_RESET 0x6f5f860u       /* hash 0xB88626548BB4610B; 2 slots, v0.6 0x6ac26 and 0x409b1 / 0x40a18 */
#define H_AUDIO_GET 0x6fb7560u         /* hash 0xD3772573BB676DDD; 1 slot {hash}, float result, v0.6 FUN_0019c2f1 (0x9c330) */
#define H_AUDIO_SET 0x6fb76e0u         /* hash 0x8F569CB89CA9B778; 2 slots {hash, float}, v0.6 FUN_0019c2f1 (0x9c30b) */
#define H_IS_JUMPING 0x70373f0u        /* hash 0xFF5F4068312543A6; 2 slots, bool result, v0.6 0xa7db */
#define H_SPEED_VECTOR 0x6f64340u      /* tsv: GET_ENTITY_SPEED_VECTOR(Entity, BOOL relative) -> Vector3; 3 slots, v0.6 0xa85f */
#define H_HEIGHT_ABOVE 0x6f6cd60u      /* hash 0x5F709C16F2C4A451; 3 slots {ped, 0}, float result, v0.6 0xa8c4 */
#define H_SET_VELOCITY 0x6f61490u      /* tsv: SET_ENTITY_VELOCITY(Entity, Vector3); 4 slots, v0.6 0xa966 */
#define H_OWNED_EXPLOSION 0x6f54b00u   /* tsv: ADD_OWNED_EXPLOSION(Entity owner, Vector3 pos, int type, float damage, BOOL audible, BOOL invisible, float shake); 9 slots, v0.6 0x95e05 */
#define H_BURN_QUERY 0x6f54230u        /* hash 0x31DA83C1E4283C8E; v0.6 0x13e60e.c @ 0x3faf1 and Burn branch */
#define H_BURN_STOP 0x6f54310u         /* tsv: SET_ENTITY_COLLISION; v0.6 0x13e60e.c, release before 0x3faf1; same fire-off call in FUN_0019c7ce case 3 */
#define H_BURN_START 0x6f54400u        /* hash 0x5BB297DD3B238BE7; v0.6 FUN_0013e60e, Burn branch; 5 slots */
#define H_BURN_GATE 0x6f5e260u         /* hash 0x53BB98DC221A3EDA; v0.6 FUN_0013e60e, second getter before ignition */
#define BURN_DAMAGE_CHANNEL 8


typedef struct Latch {
	int on;
	FxEntity ped;
} Latch;

static uint32_t s_frame;   /* stands in for the v0.6 frame counter 0x11a348 */
static uint32_t s_pending; /* atomic single-slot mailbox: page:8, action:8, arg:16 */

static Latch s_god;
static uint64_t s_godSaved, s_godDamageable; /* v0.6 0x14e9c4 / 0x14e9c8 */
static Latch s_noRagdoll, s_infHealth, s_breath, s_ignore, s_freeze, s_seatbelt, s_thin, s_mute, s_crouch, s_actionMode;
static Latch s_invisible, s_flash, s_sweat, s_burn;
static int s_burnLit; /* only extinguish a fire started by this row */
static uint32_t s_freezeAge;
static uint64_t s_seatbeltFlag; /* v0.6 0x1843d8: config flag 3 as found */
static int32_t s_invisiblePct, s_sweatApplied = -1, s_wetLast, s_slowLast;
static int s_menuSlow, s_weaponSlow;
static int s_noiseOn;
static int32_t s_noiseLast;
static float s_noiseSaved[2];
static int s_jumpPrev;
static uint32_t s_jumpBoost, s_jumpWindow;
static int s_suicide; /* v0.6 0x1517f0: 0 idle, 1 killing, 2 waiting for the respawn */
static uint32_t s_suicideTicks;
static uint32_t s_vehFrame;
static int s_onFoot;
static int s_actionModeOwned;
static SelfCrouchOwner s_crouchOwner;
static FxEntity s_wetPed;


static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}
static float slot_float(uint64_t slot)
{
	union { uint32_t u; float f; } v = {(uint32_t)slot};
	return v.f;
}
/* FUN_0019a0df with n == 2, 3 and 4. */
static uint64_t ped2(uintptr_t h, FxEntity e)
{
	uint64_t a[2] = {e.slot[0], e.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(h, a, 2, out);
	return out[0];
}
static uint64_t ped3(uintptr_t h, FxEntity e, uint64_t a2)
{
	uint64_t a[3] = {e.slot[0], e.slot[1], a2}, out[4] = {0, 0, 0, 0};
	fx_native(h, a, 3, out);
	return out[0];
}
static uint64_t ped4(uintptr_t h, FxEntity e, uint64_t a2, uint64_t a3)
{
	uint64_t a[4] = {e.slot[0], e.slot[1], a2, a3}, out[4] = {0, 0, 0, 0};
	fx_native(h, a, 4, out);
	return out[0];
}
static uint64_t plain(uintptr_t h, uint64_t a0, uint64_t a1, int slots)
{
	uint64_t a[2] = {a0, a1}, out[4] = {0, 0, 0, 0};
	fx_native(h, a, slots, out);
	return out[0];
}

/* v0.6 0xa2da: GET_VEHICLE_PED_IS_IN {ped, 0}, 3 slots; "on foot" is result slot 0 == 0.
 * Asked at most once per tick and only by the rows that need it. */
static int on_foot(FxEntity ped)
{
	if (s_vehFrame != s_frame) {
		s_vehFrame = s_frame;
		s_onFoot = ped3(H_VEHICLE_PED_IS_IN, ped, 0) == 0;
	}
	return s_onFoot;
}

/* v0.6 FUN_0019c0a1: the latch shared by Seatbelt, Thin body, Mute pain and the stances.
 * cb(ped, 1) on the rising edge, cb(ped, 2) on a refresh tick, cb(old ped, 0) when the row is
 * switched off or the player ped changed. */
static void latch_run(int want, Latch* l, FxEntity ped, void (*cb)(FxEntity, int), int refresh)
{
	int mode = 1;
	if (l->on) {
		if (want && same(l->ped, ped)) {
			if (!refresh) return;
			mode = 2;
		} else {
			if (fx_valid(l->ped)) cb(l->ped, 0);
			l->on = 0;
			if (!want) return;
		}
	} else if (!want) {
		return;
	}
	cb(ped, mode);
	l->on = 1;
	l->ped = ped;
}

/* ---- God mode: v0.6 FUN_00167753 plus the block at 0x95ff..0x97d4 ---- */
static const uint8_t kGodIds[9] = {1, 2, 4, 7, 8, 10, 11, 12, 17};  /* v0.6 .rodata 0x101e67 */
static const uint8_t kHealthIds[3] = {7, 10, 17};                    /* v0.6 .rodata 0xfb6c4 */

static void god_apply(FxEntity ped, int on)
{
	ped3(H_ENTITY_INVINCIBLE, ped, (uint64_t)on);
	ped3(H_GOD_SEAT, ped, on || (g_selfSeatbelt && s_seatbelt.on && same(s_seatbelt.ped, ped)));
	for (int i = 0; i < 9; i++) {
		int burn = kGodIds[i] == BURN_DAMAGE_CHANNEL && s_burn.on && same(s_burn.ped, ped);
		ped4(H_DAMAGE_SCALE, ped, kGodIds[i], fx_float(on || burn ? 0.0f : 1.0f));
	}
}
static int god_wanted(void)
{
	return g_selfGod != 0 && !s_suicide; /* v0.6 0x2cce5 zeroes the toggle while Suicide runs */
}
static void god_restore(void)
{
	god_apply(s_god.ped, 0); /* v0.6 0x9642 */
	ped4(H_GOD_SET, s_god.ped, (uint64_t)(int64_t)(int32_t)s_godSaved, 0); /* 0x966f */
	ped3(H_CAN_BE_DAMAGED, s_god.ped, s_godDamageable); /* 0x9689 */
	s_god.on = 0;
}
static void god_tick(FxEntity ped)
{
	int want = god_wanted(), phase = s_frame % 15 == 0;
	if (want && !(s_god.on && same(s_god.ped, ped))) {
		if (s_god.on) god_restore();                  /* apply the off path to the previous ped */
		s_godSaved = ped2(H_GOD_GET, ped);             /* 0x96ee */
		s_godDamageable = ped2(H_GET_CAN_BE_DAMAGED, ped) & 1; /* 0x96fe */
		s_god.on = 1;
		s_god.ped = ped;
		god_apply(ped, 1);                             /* 0x973b */
	} else if (!want && s_god.on) {
		god_restore();
	} else if (want && phase) {
		god_apply(ped, 1);                             /* 0x96bf */
	}
	if (want && phase) {                               /* 0x9740..0x97cf */
		if ((uint8_t)ped2(H_GOD_GET, ped) != 0xff) ped4(H_GOD_SET, ped, 0xff, 0);
		if (ped2(H_GET_CAN_BE_DAMAGED, ped) & 1) ped3(H_CAN_BE_DAMAGED, ped, 0);
	}
}

/* Burn mode: v0.6 0x13e60e.c @ 0x3faf1..0x3fc2b (retire the old fire,
 * then update damage channel 8 via 0x19bff6.c) and the ignition branch at
 * lines 1691..1709. Keep fire protection until our fire is no longer reported. */
static void burn_tick(FxEntity ped, int have_ped)
{
	int want = have_ped && g_selfBurnMode != 0;
	int phase = s_frame % 30 == 0;
	if (s_burn.on && (!want || !same(s_burn.ped, ped))) {
		FxEntity old = s_burn.ped;
		if (fx_valid(old)) {
			if (s_burnLit) {
				int burning = (ped2(H_BURN_QUERY, old) & 1) != 0;
				if (!burning || phase) ped4(H_BURN_STOP, old, 0, 0);
				if (burning) return;
			}
			if (!s_god.on || !same(s_god.ped, old))
				ped4(H_DAMAGE_SCALE, old, BURN_DAMAGE_CHANNEL, fx_float(1.0f));
		}
		s_burn.on = s_burnLit = 0;
	}
	if (!want) return;
	if (!s_burn.on || phase) {
		ped4(H_DAMAGE_SCALE, ped, BURN_DAMAGE_CHANNEL, fx_float(0.0f));
		s_burn = (Latch){1, ped};
	}
	if (phase && on_foot(ped) && !(ped2(H_BURN_QUERY, ped) & 1) && !(ped2(H_BURN_GATE, ped) & 1)) {
		uint64_t args[5] = {ped.slot[0], ped.slot[1], fx_float(1.0f), 0, 0};
		fx_native(H_BURN_START, args, 5, 0);
		s_burnLit = 1;
	}
}

/* ---- No ragdoll: v0.6 0x97d4..0x988a ---- */
static void no_ragdoll_tick(FxEntity ped)
{
	if (s_noRagdoll.on && (!g_selfNoRagdoll || !same(s_noRagdoll.ped, ped))) {
		ped3(H_CAN_RAGDOLL, s_noRagdoll.ped, 1);
		s_noRagdoll.on = 0;
	}
	if (g_selfNoRagdoll) {
		if (!s_noRagdoll.on || s_frame % 15 == 0) {
			ped3(H_CAN_RAGDOLL, ped, 0);
			s_noRagdoll.ped = ped;
			s_noRagdoll.on = 1;
		}
	}
}

/* v0.6 0x9a87..0x9b0f: read state, maximum and current health; top up when alive and short.
 * Returns whether the state and maximum permit the operation. */
static int32_t heal_to_max(FxEntity ped)
{
	int32_t state = (int32_t)ped2(H_PED_STATE, ped);
	int32_t max = (int32_t)ped2(H_MAX_HEALTH, ped);
	int32_t cur = (int32_t)ped2(H_GET_HEALTH, ped);
	if (state <= 4 && max > 0 && cur < max) {
		uint64_t a[7] = {ped.slot[0], ped.slot[1], (uint64_t)max & 0x7fffffffu, 0, 0, 0, 0};
		fx_native(H_SET_HEALTH, a, 7, 0);
	}
	return state <= 4 && max > 0;
}

/* ---- Infinite health: v0.6 0x988a..0x9b0f ---- */
static void inf_health_tick(FxEntity ped)
{
	int want = g_selfInfHealth != 0 && !s_suicide; /* v0.6 0x2ccdf zeroes it during Suicide */
	if (s_infHealth.on && (!want || s_god.on || !same(s_infHealth.ped, ped))) {
		if (!(s_god.on && same(s_god.ped, s_infHealth.ped)))
			for (int i = 0; i < 3; i++) ped4(H_DAMAGE_SCALE, s_infHealth.ped, kHealthIds[i], fx_float(1.0f)); /* 0x9929 */
		s_infHealth.on = 0;
	}
	if (!want) return;
	/* 0x9982: leave the scales alone while God mode owns them. */
	if (!s_god.on && (!s_infHealth.on || s_frame % 15 == 0)) {
		for (int i = 0; i < 3; i++) ped4(H_DAMAGE_SCALE, ped, kHealthIds[i], fx_float(0.25f));
		s_infHealth.ped = ped;
		s_infHealth.on = 1;
	}
	if ((int32_t)ped2(H_PED_STATE, ped) == 5) ped2(H_STATE5_CALL, ped); /* 0x9a4b..0x9a6a */
	heal_to_max(ped);
}

/* ---- Infinite breath: v0.6 0xa970..0xaa56 ---- */
static void breath_tick(FxEntity ped)
{
	if (s_breath.on && (!g_selfInfBreath || !same(s_breath.ped, ped))) {
		ped3(H_BREATH, s_breath.ped, fx_float(-1.0f));
		s_breath.on = 0;
	}
	if (g_selfInfBreath) {
		if (!s_breath.on || s_frame % 15 == 0) {
			ped3(H_BREATH, ped, fx_float(100000.0f)); /* 0x47c35000 */
			s_breath.on = 1;
			s_breath.ped = ped;
		}
	}
}

/* ---- Lock sweat + Sweat (%): v0.6 0xa0b7..0xa2bc. The v0.6 convenience that moving the slider
 * switches the lock on (0xa09b) writes menu state and is left to the menu. ---- */
static void sweat_tick(FxEntity ped)
{
	int32_t want = g_selfLockSweat ? g_selfSweat : -1;
	if (want < 0) {
		if (s_sweatApplied >= 0) {
			ped3(H_SWEAT_SET, s_sweat.ped, fx_float(-1.0f)); /* 0xa1a4 */
			s_sweatApplied = -1;
		}
		return;
	}
	float cur = slot_float(ped2(H_SWEAT_GET, ped));
	float target = (float)want * 0.01f; /* .rodata 0xd3858 */
	int moved = !same(ped, s_sweat.ped);
	if (want == s_sweatApplied && !moved && !(target + -0.005f > cur) && !(cur > target + 0.005f)) return;
	if (s_sweatApplied >= 0 && moved) ped3(H_SWEAT_SET, s_sweat.ped, fx_float(-1.0f)); /* 0xa258 */
	ped3(H_SWEAT_SET, ped, fx_float(target));                                          /* 0xa28e */
	s_sweatApplied = want;
	s_sweat.ped = ped;
}

/* ---- Wet clothes: v0.6 0x40819..0x408a9; Auto-clean: 0x408af..0x4090b ---- */
static void wet_tick(FxEntity ped)
{
	int32_t wet = g_selfWetClothes;
	if (s_wetLast && !same(s_wetPed, ped)) {
		ped2(H_CLEAN_D, s_wetPed);
		s_wetLast = 0;
	}
	if (wet != s_wetLast || (wet != 0 && s_frame % 60 == 7)) {
		if (wet == 0) {
			ped2(H_CLEAN_D, ped);
		} else {
			ped3(H_WET_LEVEL, ped, fx_float((float)wet * 0.4975f)); /* .rodata 0xd38f4 */
			ped3(H_WET_ON, ped, fx_float(1.0f));
		}
		s_wetLast = wet;
		s_wetPed = ped;
	}
	if (g_selfAutoClean && s_frame % 30 == 11) {
		ped2(H_CLEAN_A, ped);
		ped4(H_CLEAN_B, ped, 0x11, 0);
		ped2(H_CLEAN_C, ped);
	}
}

/* ---- Super jump + Jump height: v0.6 0xa760..0xa96b ---- */
/* sqrt(h * 19.62 + 0.962361) - 0.981 for the ten heights 2,4,6,9,12,16,20,25,32,40 m of .rodata
 * 0xfb6d0 (constants 0xd3a98, 0xd3a34, 0xd3948), precomputed because the menu has no libm. */
static const float kJumpSpeed[10] = {5.359533f,  7.932045f,  9.913144f,  12.343503f, 14.394382f,
                                     16.763925f, 18.852365f, 21.187951f, 24.094933f, 27.050454f};
static void jump_tick(FxEntity ped)
{
	if (!g_selfSuperJump || !on_foot(ped)) {
		s_jumpWindow = s_jumpBoost = 0; /* 0xa790 */
		s_jumpPrev = 0;
		return;
	}
	int32_t h = g_selfJumpHeight;
	int idx = h <= 0 ? 0 : h > 10 ? 9 : h - 1; /* 0xa777..0xa7ae */
	int jumping = (int)(ped2(H_IS_JUMPING, ped) & 1);
	if (jumping && !s_jumpPrev) {
		s_jumpBoost = 3;    /* 6 at 60 fps */
		s_jumpWindow = 360; /* 720 at 60 fps */
		s_jumpPrev = 1;
	} else {
		s_jumpPrev = jumping;
		if (!(s_jumpWindow | s_jumpBoost)) return;
	}
	uint64_t a[4] = {ped.slot[0], ped.slot[1], 0, 0}, v[4] = {0, 0, 0, 0};
	fx_native(H_SPEED_VECTOR, a, 3, v);
	float vz = slot_float(v[1]), z;
	if (s_jumpBoost) {
		--s_jumpBoost;
		z = kJumpSpeed[idx];
		if (!(z > vz)) return;
	} else {
		/* the fall limiter that keeps the landing survivable */
		float above = slot_float(ped3(H_HEIGHT_ABOVE, ped, 0));
		float limit = 4.0f < above ? -8.0f : -5.0f;
		z = limit;
		if (!(limit > vz)) {
			z = vz;
			if (vz > -1.0f && 1.2f > above) {
				s_jumpWindow = 0; /* landed */
				return;
			}
		}
		if (s_jumpWindow) --s_jumpWindow;
		if (!(limit > vz)) return;
	}
	a[2] = v[0]; /* x,y unchanged */
	a[3] = fx_float(z);
	fx_native(H_SET_VELOCITY, a, 4, 0);
}

/* ---- Everyone ignores you: v0.6 0xaa56..0xabae ---- */
static void ignore_tick(FxEntity ped)
{
	if (s_ignore.on && (!g_selfIgnore || !same(s_ignore.ped, ped))) {
		ped3(H_IGNORE_PLAYER, s_ignore.ped, 0);
		s_ignore.on = 0;
	}
	if (g_selfIgnore) {
		if (!s_ignore.on) plain(H_IGNORE_ONCE, 0, 0, 1);
		plain(H_IGNORE_F1, 0, 0, 0);
		plain(H_IGNORE_F2, 0, 0, 0);
		plain(H_IGNORE_F3, 1, 0, 1);
		if (!s_ignore.on || s_frame % 30 == 3 || !same(s_ignore.ped, ped)) {
			ped3(H_IGNORE_PLAYER, ped, 1);
			s_ignore.on = 1;
			s_ignore.ped = ped;
		}
	}
}

/* ---- Slow motion: v0.6 0xac5c..0xacd7, levels from .rodata 0xfb700 ---- */
static void slow_motion_tick(void)
{
	static const float kLevel[5] = {1.0f, 0.75f, 0.5f, 0.25f, 0.30f};
	int32_t v = g_selfSlowMotion;
	if (v < 0 || v > 3) v = 0;
	if (s_menuSlow) v = 3;
	else if (s_weaponSlow) v = 4; /* v0.6 .text 0x96185 / 0x961b3, 0.30x */ /* v0.6 0xac76..0xac91 */
	if (v == s_slowLast && (v == 0 || s_frame % 30 != 0)) return;
	plain(H_TIME_SCALE, fx_float(kLevel[v]), 0, 1);
	s_slowLast = v;
}

void self_effects_set_menu_slow(int active) { s_menuSlow = active != 0; }

/* ---- Freeze position: v0.6 0x3fd8b..0x40011. v0.6 re-sends the freeze after 30 ticks and delays
 * the release for as long as a raw game call (0x561a70, a value it remembers at the freeze)
 * answers differently; fx.h has no such call, so here the release is immediate. ---- */
static void freeze_tick(FxEntity ped)
{
	if (g_selfFreeze && s_freeze.on && same(s_freeze.ped, ped)) {
		if (++s_freezeAge < 30) return;
		s_freezeAge = 0;
		ped3(H_FREEZE, ped, 1);
		return;
	}
	if (s_freeze.on) {
		if (fx_valid(s_freeze.ped)) ped3(H_FREEZE, s_freeze.ped, 0);
		s_freeze.on = 0;
	}
	if (g_selfFreeze) {
		ped3(H_FREEZE, ped, 1);
		s_freeze.on = 1;
		s_freeze.ped = ped;
		s_freezeAge = 0;
	}
}
void self_effects_set_weapon_slow(int active) { s_weaponSlow = active != 0; }


/* ---- Seatbelt: v0.6 FUN_0019c12f (0x9c12f). Ped config flag 3 is read before it is set and
 * put back as found. ---- */
static void seatbelt_cb(FxEntity ped, int mode)
{
	uint64_t flag = 1, seat = 1;
	if (mode == 0) {
		seat = s_god.on && same(s_god.ped, ped); /* 0x9c171: God mode keeps this one */
		flag = s_seatbeltFlag;
	} else if (mode == 1) {
		s_seatbeltFlag = ped3(H_GET_CONFIG_FLAG, ped, 3) & 1;
	}
	ped3(H_GOD_SEAT, ped, seat);
	ped4(H_SET_CONFIG_FLAG, ped, 3, flag);
}
/* ---- Thin body: v0.6 0x9c1bf; Mute pain sounds: 0x9c1e5; Stance "Action mode": FUN_0019c270 ---- */
static void thin_cb(FxEntity ped, int mode)
{
	ped4(H_THIN_BODY, ped, mode ? fx_float(0.05f) : 0, mode != 0); /* 0x3d4ccccd */
}
static void mute_cb(FxEntity ped, int mode)
{
	ped3(H_MUTE_PAIN, ped, mode != 0);
}
static void crouch_cb(FxEntity ped, int mode)
{
	self_stance_crouch(ped, mode, &s_crouchOwner);
}

static void action_mode_cb(FxEntity ped, int mode)
{
	if (mode == 0) {
		if (!s_actionModeOwned) return;
		s_actionModeOwned = 0;
	} else {
		if (mode == 1) s_actionModeOwned = 0;
		if (ped2(H_IN_ACTION_MODE, ped) & 1) return;
		s_actionModeOwned = 1;
	}
	ped4(H_ACTION_MODE, ped, mode != 0, 0xffffffffu);
}

/* ---- Invisible + Invisible alpha (%): v0.6 0x2c18b..0x2c2fc.
 * v0.6 hides the ped at 0 % with 0x6f60110 {ped, 0} and can only undo that through raw game
 * calls (FUN_0016aadd: 0x1a42400 / 0x3ad2390). This port therefore sends alpha 0 at 0 %, the
 * call v0.6 itself makes for Flash invisibility (0x40a2b), which 0x6f5f860 undoes. ---- */
static void invisible_send(FxEntity ped, int32_t pct)
{
	ped4(H_ALPHA_SET, ped, (uint64_t)(pct * 255 / 100), 0);
	s_invisiblePct = pct;
}
static void invisible_tick(FxEntity ped)
{
	int32_t pct = g_selfInvisibleAlpha;
	pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
	if (s_invisible.on && (!g_selfInvisible || !same(s_invisible.ped, ped))) {
		if (fx_valid(s_invisible.ped)) ped2(H_ALPHA_RESET, s_invisible.ped); /* 0x6ac26 */
		s_invisible.on = 0;
	}
	if (!g_selfInvisible) return;
	if (!s_invisible.on) {
		s_invisible.on = 1;
		s_invisible.ped = ped;
		invisible_send(ped, pct);
	} else if (pct != s_invisiblePct || s_frame % 30 == 9) {
		invisible_send(ped, pct);
	}
}

/* ---- Flash invisibility: v0.6 0x40910..0x40a48 (yields to Invisible) ---- */
static void flash_tick(FxEntity ped)
{
	int blink = g_selfFlashInvis && !g_selfInvisible;
	if (s_flash.on && !(blink && same(s_flash.ped, ped))) {
		if (fx_valid(s_flash.ped) && !(g_selfInvisible && g_selfInvisibleAlpha > 0 && same(s_flash.ped, ped)))
			ped2(H_ALPHA_RESET, s_flash.ped); /* 0x409b1 */
		s_flash.on = 0;
	}
	if (!blink || s_frame % 5 != 0) return; /* period 10 at 60 fps */
	if ((s_frame / 5) & 1) ped4(H_ALPHA_SET, ped, 0, 0);
	else ped2(H_ALPHA_RESET, ped);
	s_flash.on = 1;
	s_flash.ped = ped;
}

/* ---- Noise: v0.6 0x40a50..0x40b5e with FUN_0019c2f1. Two audio scalars (hashes from .rodata
 * 0xd4940) are read once, set to (choice - 1) * 0.25 and put back when the row returns to Off. ---- */
static const uint32_t kNoiseHash[2] = {0x072b3ff4u, 0xd058819fu};
static void noise_tick(void)
{
	int32_t v = g_selfNoise;
	if (v < 1 || v > 4) {
		if (s_noiseOn) {
			for (int i = 0; i < 2; i++) plain(H_AUDIO_SET, kNoiseHash[i], fx_float(s_noiseSaved[i]), 2);
			s_noiseOn = 0;
		}
		return;
	}
	if (!s_noiseOn) {
		for (int i = 0; i < 2; i++) {
			float old = slot_float(plain(H_AUDIO_GET, kNoiseHash[i], 0, 1));
			s_noiseSaved[i] = 0.0f <= old ? (old < 1.0f ? old : 1.0f) : 1.0f;
		}
	} else if (s_noiseLast == v && s_frame % 60 != 21) {
		return;
	}
	for (int i = 0; i < 2; i++) plain(H_AUDIO_SET, kNoiseHash[i], fx_float((float)(v - 1) * 0.25f), 2);
	s_noiseOn = 1;
	s_noiseLast = v;
}

/* ---- Suicide (50/5): v0.6 0x2ccb2..0x2cdf2. God mode and Infinite health are held off, the
 * health is written to 0 for at most 30 ticks, and both come back once the ped has been alive
 * again for 91 ticks (or after 1801). ---- */
static void suicide_tick(FxEntity ped)
{
	if (!s_suicide) return;
	int32_t state = (int32_t)ped2(H_PED_STATE, ped);
	++s_suicideTicks;
	if (s_suicide == 1 && s_suicideTicks >= 2) {
		if (state <= 4) {
			uint64_t a[7] = {ped.slot[0], ped.slot[1], 0, 0, 0, 0, 0};
			fx_native(H_SET_HEALTH, a, 7, 0);
			if (s_suicideTicks < 31) return;
		}
		s_suicide = 2;
	} else if (s_suicide == 2 && (s_suicideTicks >= 1801 || (s_suicideTicks >= 91 && state == 0))) {
		s_suicide = 0;
	}
}

/* ---- actions ---- */

/* Full heal (43/1): v0.6 0x9a78..0x9b43. v0.6 also runs FUN_001677f9 (raw game calls on the ped
 * object); that part is not reachable through fx.h and is not done here. */
static int act_full_heal(FxEntity ped)
{
	return heal_to_max(ped);
}
/* Clean player (43/2): v0.6 0x9fe7..0xa071 */
static int act_clean(FxEntity ped)
{
	ped2(H_CLEAN_A, ped);
	ped4(H_CLEAN_B, ped, 0x11, 0);
	ped2(H_CLEAN_C, ped);
	ped2(H_CLEAN_D, ped);
	if (!g_selfLockSweat) ped2(H_CLEAN_SWEAT, ped);
	return 1;
}
/* Refill armour (43/5): v0.6 0xabbd..0xac51, six slots */
static int act_armour(FxEntity ped)
{
	int filled = 0;
	for (uint64_t slot = 0; slot < 6; slot++) {
		uint64_t cap = ped3(H_ARMOUR_GET, ped, slot);
		if (slot_float(cap) > 0.0f) {
			ped4(H_ARMOUR_SET, ped, cap & 0xffffffffu, slot);
			++filled;
		}
	}
	return filled != 0;
}
/* Set health (58/264): v0.6 0x3f036..0x3f8ee. Above 99 % v0.6 skips the write and relies on
 * FUN_001677f9 (raw game calls); this port runs the Full heal sequence of 0x9a87 there. */
static int act_set_health(FxEntity ped)
{
	int32_t max = (int32_t)ped2(H_MAX_HEALTH, ped);
	int32_t pct = g_selfHealth < 5 ? 5 : g_selfHealth > 100 ? 100 : g_selfHealth;
	if (max <= 0) return 0;
	if ((int32_t)ped2(H_PED_STATE, ped) > 4) return 0;
	if (pct > 99) return heal_to_max(ped);
	uint64_t a[7] = {ped.slot[0], ped.slot[1], (uint64_t)((int64_t)pct * max / 100), 0, 0, 0, 0};
	fx_native(H_SET_HEALTH, a, 7, 0);
	return 1;
}

/* Explode myself (58/1285): v0.6 FUN_001959e2 case 5 (0x95d70..0x95e0d). The choice 1..28
 * indexes the type bytes of .rodata 0xfc340; damage 1.0, audible 1, invisible 0, shake 0.3
 * come from .rodata 0xd3ae0. */
static const uint8_t kExplosionType[29] = {0,  0,  1,  2,  3,  4,  5,  6,  7,  17, 39, 45, 56, 11, 38,
                                           22, 25, 26, 33, 21, 15, 24, 13, 14, 8,  9,  10, 16, 20};
static int act_explode(FxEntity ped)
{
	FxVec3 p;
	int32_t pick = g_selfExplode;
	if (pick < 1 || pick > 28) return 0;
	if (!fx_coords(ped, &p)) return 0;
	uint64_t a[9] = {ped.slot[0], ped.slot[1], fx_xy(p.x, p.y), fx_float(p.z), kExplosionType[pick],
	                 fx_float(1.0f), 1, 0, fx_float(0.3f)};
	fx_native(H_OWNED_EXPLOSION, a, 9, 0);
	return 1;
}
#define H_RAGDOLL_BLAST 0x6f55d00u /* 0xC5985661AC45DA60; v0.6 0x68a70 and 0x458fe, 8 slots */
#define H_DAMAGE_PACK 0x704a760u /* 0x7734F6C0B9206E78; v0.6 0x3efa7, 5 slots */

/* v0.6 0x13e60e.c @ 0x3e766 and 0x45879; 0x168a26.c @ 0x68a26.
 * Pinball (the fourth v0.6 exclusion) has no game effect in this port. */
static int act_ragdoll(FxEntity ped)
{
	FxVec3 p;
	if (g_selfGod || g_selfNoRagdoll || g_selfForcefield ||
	    ped3(H_VEHICLE_PED_IS_IN, ped, 0) || !fx_coords(ped, &p)) return 0;
	uint64_t args[8] = {fx_xy(p.x + 0.6f, p.y), fx_float(p.z - 1.0f), 10, 0, 0, 0, 1, 0};
	fx_native(H_RAGDOLL_BLAST, args, 8, 0);
	args[1] = fx_float(p.z - 0.7f);
	args[2] = 12;
	args[4] = fx_float(0.02f);
	fx_native(H_RAGDOLL_BLAST, args, 8, 0);
	return 1;
}

/* v0.6 0x13e60e.c @ 0x3ed1d..0x3edbc and 0x3ef74..0x3efac.
 * Absolute game globals as encoded, not image-relative native offsets. The registry indexes
 * linked lists in bucket order, skipping invalid links and visiting at most 64 per bucket. */
static int damage_pack_pointer(uint64_t p)
{
	return p >= 0x10000 && p < UINT64_C(0x800000000000) && !(p & 7);
}
static int act_damage_pack(FxEntity ped)
{
	int32_t index = g_selfDamagePack;
	if (index < 0 || index > 1066) return 0;
	uint64_t buckets = fx_read64(UINT64_C(0xd17dc10));
	uint32_t count = fx_read32(UINT64_C(0xd17dc18));
	if (!damage_pack_pointer(buckets) || count >= 0x10000 ||
	    buckets + count * UINT64_C(8) > UINT64_C(0x800000000000)) return 0;
	for (uint32_t i = 0; i < count; ++i) {
		uint64_t node = fx_read64(buckets + i * UINT64_C(8));
		for (int j = 0; j < 64 && damage_pack_pointer(node) && node < UINT64_C(0x7fffffffffe8); ++j) {
			if (index-- == 0) {
				uint32_t hash = fx_read32(node);
				if (!hash) return 0;
				uint64_t args[5] = {ped.slot[0], ped.slot[1], hash, 0, fx_float(1.0f)};
				fx_native(H_DAMAGE_PACK, args, 5, 0);
				return 1;
			}
			if (j != 63) node = fx_read64(node + 0x10);
		}
	}
	return 0;
}

static uint32_t request_word(int32_t page, uint8_t action, int32_t arg)
{
	if (page <= 0 || page > UINT8_MAX || arg < 0 || arg > UINT16_MAX ||
	    (action != 43 && action != 50 && action != 58)) return 0;
	int32_t rows = self_menu_count(page);
	for (int32_t i = 0; i < rows; ++i) {
		MenuItem item;
		if (self_menu_item(page, i, &item, 0) && (item.type == 0 || item.type == 4) &&
		    item.action == action && item.arg == arg)
			return ((uint32_t)page << 24) | ((uint32_t)action << 16) | (uint32_t)arg;
	}
	return 0;
}

int self_effects_request(int32_t page, uint8_t action, int32_t arg)
{
	uint32_t word = request_word(page, action, arg), empty = 0;
	return word && __atomic_compare_exchange_n(&s_pending, &empty, word, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

static int perform(uint32_t word)
{
	if (!word) return 0;
	uint8_t action = (uint8_t)(word >> 16);
	uint16_t arg = (uint16_t)word;
	if (action != 43 && !(action == 50 && arg == 5) &&
	    !(action == 58 && (arg == 257 || arg == 258 || arg == 259 || arg == 264 || arg == 1285))) return 0;
	FxEntity ped;
	if (!fx_player(&ped)) return 0;
	switch (action) {
	case 43:
		if (arg == 1) return act_full_heal(ped);
		if (arg == 2) return act_clean(ped);
		if (arg == 5) return act_armour(ped);
		return 0;
	case 50:

		if (arg == 5) {
			if (!s_suicide) {
				s_suicide = 1;
				s_suicideTicks = 0;
			}
			return 1;
		}
		return 0;
	case 58:
		if (arg == 257) return act_ragdoll(ped);
		if (arg == 258) return act_damage_pack(ped);
		if (arg == 259) { /* Clear blood: v0.6 0x3edea */
			ped2(H_CLEAN_A, ped);
			return 1;
		}
		if (arg == 264) return act_set_health(ped);
		if (arg == 1285) return act_explode(ped);
		return 0;
	default: return 0;
	}
}

int self_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	return perform(request_word(page, action, arg));
}

void self_effects_tick(void)
{
	FxEntity ped = {{0, 0}};
	++s_frame;
	uint32_t word = __atomic_exchange_n(&s_pending, 0, __ATOMIC_ACQUIRE);
	if (word) {
		if (perform(word)) fx_sound_ok();
		else fx_sound_fail();
	}
	slow_motion_tick(); /* global, including the ESP menu override when no ped exists */
	if (!fx_player(&ped)) {
		burn_tick(ped, 0); /* retire a still-valid previous ped */
		return;
	}
	suicide_tick(ped);
	god_tick(ped);
	burn_tick(ped, 1);
	no_ragdoll_tick(ped);
	inf_health_tick(ped);
	if (g_selfInfStamina) ped3(H_STAMINA, ped, fx_float(1.0f)); /* v0.6 0x9b48..0x9b76, every frame */
	sweat_tick(ped);
	jump_tick(ped);
	breath_tick(ped);
	ignore_tick(ped);
	latch_run(g_selfSeatbelt != 0, &s_seatbelt, ped, seatbelt_cb, s_frame % 30 == 0); /* v0.6 0x3fc60 */
	latch_run(g_selfThinBody != 0, &s_thin, ped, thin_cb, 1);                          /* v0.6 0x3fc75 */
	latch_run(g_selfMutePain != 0, &s_mute, ped, mute_cb, s_frame % 30 == 0);          /* v0.6 0x3fc95 */
	/* v0.6 0x3fcb4/0x3fce6: independent on-foot latches, refreshed every 30 frames. */
	if (g_selfStance == 1 || s_crouch.on)
		latch_run(g_selfStance == 1 && on_foot(ped), &s_crouch, ped, crouch_cb, s_frame % 30 == 0);
	if (g_selfStance == 2 || s_actionMode.on)
		latch_run(g_selfStance == 2 && on_foot(ped), &s_actionMode, ped, action_mode_cb, s_frame % 30 == 0);
	freeze_tick(ped);
	wet_tick(ped);
	flash_tick(ped);
	noise_tick();
	invisible_tick(ped);
}

#ifdef SELF_EFFECTS_TEST
void self_effects_reset(void)
{
	static const Latch off;
	s_god = s_noRagdoll = s_infHealth = s_breath = s_ignore = s_freeze = s_seatbelt = s_thin = s_mute = off;
	s_crouchOwner = (SelfCrouchOwner){0};
	s_crouch = s_actionMode = s_invisible = s_flash = s_sweat = s_burn = off;
	s_burnLit = 0;
	s_frame = s_freezeAge = s_jumpBoost = s_jumpWindow = s_suicideTicks = s_vehFrame = 0;
	s_godSaved = s_godDamageable = s_seatbeltFlag = 0;
	s_invisiblePct = s_wetLast = s_slowLast = s_noiseLast = 0;
	s_weaponSlow = 0;
	s_sweatApplied = -1;
	s_noiseOn = s_jumpPrev = s_suicide = s_onFoot = s_menuSlow = s_actionModeOwned = 0;
	__atomic_store_n(&s_pending, 0, __ATOMIC_RELAXED);
}
#endif
