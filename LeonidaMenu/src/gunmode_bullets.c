/* Tenfold bullets, Guided rocket and Triggerbot (aim) of the v0.6 Weapon Menu. See gunmode_bullets.h.
 *
 * EVIDENCE. leonida06-menu.elf, FUN_00195f54 .text 0x95f54..0x98a1e (decompile: functions/0x195f54.c) and the
 * helpers named below. Natives go through FUN_0015b9cf / FUN_0019cbe9 with the game image offset in edi, so the
 * H_ handlers are offset + 0x400000 (the convention of tools/game/native_handlers.tsv). A_ addresses are
 * pointer reads and naked calls: no bias. Menu words (row value pointers of v0.6 p82): 0x182570 Tenfold
 * bullets, 0x182574 Guided rocket, 0x18256c Triggerbot; 0x182554 is Bullets > Bullet type and 0x182558 the
 * Airstrike gun; 0x14ea28 is the FPS patch choice (patches_menu.h g_patchesFps).
 *
 * Locals of the block that these rows read (the same names as GunmodeAimFrame): [rbp-0x50] ped handle, [rbp-0xc0]
 * player position, [rbp-0xe4] camera position, [rbp-0xb0] camera forward, [rbp-0x1d0] aim start = position + 1.2 *
 * forward with z + 0.6, [rbp-0x1f0] the laser end (the ray hit point, else the point 300 m along the aim),
 * [rbp-0x2c] the squared distance player -> ray hit (1e9 without a hit), [rbp-0x1a0] player object, [rbp-0x68]
 * the object of the player's vehicle.
 *
 * Tenfold bullets, .text 0x97d7b..0x97ebd (only for a recorded shot, shotFlag):
 *   0x97d82  row 0x182570 set
 *   0x97d88  FUN_0019cec4(dist2, &ped): the weapon filter, 0 = no extra bullets (gunmode_bullets_filter)
 *   0x97d9e  spread = |laserEnd - aimStart| * 0.035 / 100 (.rodata 0xd3698, 0xd3a7c), 3-D length
 *   0x97e0a  nine passes (pushq $9, sub/jb): a = rng(201), b = rng(201), c = rng(201), FUN_00164185 each; target =
 *            laserEnd + spread * (a - 100, b - 100, c - 100)
 *   0x97eb3  FUN_0019cf1d(&ped, &aimStart, &target, hash, 25: 0x97e24 -> 0x97e9b): the 12-slot native 0x6bc89d0
 *            {from.xy, from.z, to.xy, to.z, 25, 1, hash, ped0, ped1, 1, -1.0f (0xbf800000), 1}
 *   The muzzle of all nine is the aim start, not the weapon object; the weapon filter is the one above.
 *
 * Triggerbot (aim), .text 0x969ac..0x96a6b (L2 window and the row; r13b = l2Window and (Triggerbot or Aim snap or
 * Laser sight or Magnet mode), .text 0x9670a..0x96735):
 *   0x969c2  frame - [0x1825f4] >= 8: the last Triggerbot shot lies at least eight frames back
 *   0x969d7  FUN_0019cc13(&cam, &fwd, 0, &0.9985 (0x3f7f9db2), &point, &ped): the best aligned living human ped
 *            (filter 0), 0 = none; the starting dot 0.9985 is much tighter than the 0.9 of the Aim snap
 *   0x96a1d  d2 = |point - player|^2 (player position, not the camera); FUN_0019cec4(d2, &ped) = 0 -> no shot
 *   0x96a4e  FUN_0019cf1d(&ped, &aimStart, &point, hash, 100); then [0x1825f4] = frame (0x96a6b)
 *   Repeats on invalid or stale targets cannot happen: FUN_0019cc13 only returns a live ped (FUN_0015bfc3 == 0, not
 *   an animal, not the player, not a mission ped, in 2..120 m) every call, there is no remembered target, and the
 *   eight-frame stamp is only written after a shot was sent.
 *
 * Guided rocket (0x182574):
 *   0x96624  row off: [0x1825a8] = 0 (the rocket counter; any other mode of the block leaves it alone)
 *   0x988d9  launch (shotFlag only, after the Gun mode switch): row on, counter 0, on foot ([rbp-0x68] == 0),
 *            dist2 > 100 (.rodata 0xd3a7c); the asset 0x1fef3cbd must exist (raw 0x1ed7be0), Bullet type and
 *            Airstrike gun must be off and the held weapon flags & 0x17 clear, else sound(6) (0x98940)
 *   0x98a1f  seen-set 0x182600 (256 bits) cleared, FUN_0019d1d1(player, &pos, 1) marks every projectile the player
 *            already owns; FUN_0019cf1d(&ped, &aimStart, &laserEnd, 0x1fef3cbd, 100) fires the rocket;
 *            counter = 300 (600 with an FPS patch), handle [0x182660] cleared
 *   0x97498  steering, every tick while the counter is set: the rocket handle resolves -> counter - 1, its position
 *            by FUN_0016af25 (GET_ENTITY_COORDS {h0, h1, 1}); velocity = 45 * (cam + 300 * fwd - rocket) /
 *            (|..| + 0.01) into FUN_0016c56f(.., flag 0): SET_ENTITY_VELOCITY {h0, h1, vx|vy, vz}; the counter
 *            reaching 0, or a position that cannot be read, clears it
 *   0x9757e  the handle does not resolve: a handle that was once set ends the flight; no handle yet -> look for
 *            the rocket, FUN_0019d1d1(player, &pos, 0): a live type-4 object in the pool 0xdc27178 whose owner id
 *            (entry + 0x2c) is the player ped id, 20 m (400, .rodata 0xd3704) around the player, not yet in the
 *            seen-set; FUN_0015ce1b turns it into a handle; the search runs 30 frames only (counter 300 -> 270,
 *            540 with an FPS patch), then the counter is cleared
 *
 * Deviations from v0.6, all listed:
 *   - the weapon hash and its flags come from the frame snapshot (the same FUN_0015c18a / FUN_0019cba9 pair that
 *     the block evaluated earlier in the same tick), not from a second call
 *   - the xorshift of FUN_00164185 is gunmode_rng (gunmode_props.c), a copy of the shared v0.6 state
 *   - the frame counter is the caller's (g_frame on the console); v0.6 reads 0x11a348 */
#include "gunmode_bullets.h"
#include "gunmode_props.h"
#include "patches_menu.h"
#include "weapon_menu.h"

#define H_BULLET 0x6fc89d0u       /* hash 0x389F90D37989AB34; v0.6 0x9cf88 (FUN_0019cf1d); 12 slots */
#define H_SET_VELOCITY 0x6f61490u /* SET_ENTITY_VELOCITY; v0.6 0x6c5de (FUN_0016c56f); 4 slots {h0, h1, vx|vy, vz} */

#define A_ASSET_LOOKUP 0x1ed7be0u    /* site .text 0x98905: movl $0x1ed7be0, %eax; callq *%rax: asset record or 0 */
#define A_PROJECTILE_POOL 0xdc27178u /* site .text 0x9d1df: FUN_0015b09c(pool of the owned projectiles) */
#define A_HANDLE_FROM_ENTITY 0xc962f0u /* site .text 0x5ce39: object -> Entity (offsets.h GAME_HANDLE_FROM_ENTITY) */
#define A_HANDLE_POOL_A 0xeb58108u   /* site .text 0x5c1de: FUN_0015c1d8, first pool of the handle table */
#define A_HANDLE_POOL_B 0xea3a6c0u   /* site .text 0x5c1e8: FUN_0015c1d8, second pool */

#define K_ROCKET_ASSET 0x1fef3cbdu /* the edi immediate at .text 0x9890a and the ecx immediate at .text 0x98a64 */
#define K_TENFOLD_PASSES 9         /* 0x97e08: pushq $9, then sub $1 / jb */
#define K_TENFOLD_DAMAGE 25u       /* 0x97e24: pushq $0x19; popq %r14, which 0x97e9b hands to FUN_0019cf1d as r8d */
#define K_SPREAD_RANGE 201u        /* 0x97e32: movl $0xc9, %edi for FUN_00164185 */
#define K_SPREAD_CENTRE 100        /* .rodata 0xd37d0 = -100, added to every draw */
#define K_TRIGGERBOT_SPACING 8u    /* 0x969ce: cmpl $8 */
#define K_TRIGGERBOT_DAMAGE 100u   /* 0x96a60: pushq $0x64 */
#define K_TRIGGERBOT_DOT_BITS 0x3f7f9db2u /* 0x969f9: movl $0x3f7f9db2, (%rcx) = 0.9985 */
#define K_ROCKET_DAMAGE 100u       /* 0x98a60: pushq $0x64; popq %r8 */
#define K_ROCKET_LIFE_LO 0x12cu    /* 0x98a75: 300 frames */
#define K_ROCKET_LIFE_HI 0x258u    /* 0x98a7a: 600 frames with an FPS patch */
#define K_SEARCH_END_LO 0x10eu     /* 0x975c6: the search window ends when the counter reaches 270 */
#define K_SEARCH_END_HI 0x21cu     /* 0x975b8: 540 with an FPS patch */
#define K_LAUNCH_BLOCK_FLAGS 0x17u /* 0x98938: testb $0x17, %al */
#define K_FILTER_NEVER 0x13u       /* 0x9cee7: testb $0x13 */
#define K_FILTER_NEAR 0x4u         /* 0x9cef0: testb $0x4 */
#define K_POOL_LIMIT 0x100u        /* 0x9d211: movl $0x100, %edi */
#define K_POOL_ROOM 0x200u         /* 0x5c20d: movl $0x200, %edx */
#define K_OBJECT_TYPE 4u           /* 0x9d272: cmpb $4, 0x30(%r11) */
#define K_ENTRY_SKIP 0x20u         /* 0x9d279: testb $0x20, 0x20(%r15, %r12) */
#define K_SOUND_REFUSE 6           /* 0x98940: pushq $6 for FUN_0015c645 */

#define K_SPREAD_SCALE 0.035f    /* .rodata 0xd3698 */
#define K_SPREAD_DIV 100.0f      /* .rodata 0xd3a7c */
#define K_FAR_MIN2 100.0f        /* .rodata 0xd3a7c: the filter and the rocket launch need dist2 above 10 m */
#define K_ROCKET_REACH 300.0f    /* .rodata 0xd39c8 */
#define K_ROCKET_SPEED 45.0f     /* .rodata 0xd3818 */
#define K_NORMALISE_EPS 0.01f    /* .rodata 0xd3858 */
#define K_SEARCH_RADIUS2 400.0f  /* .rodata 0xd3704 */
#define K_SECTOR 32.0f           /* .rodata 0xd3a74 */
#define K_MINUS_ONE 0xbf800000u  /* slot 10 of FUN_0019cf1d, the dword at .text 0x9cf3e */

static uint32_t s_seen[8];    /* v0.6 0x182600..0x18261f: owned projectiles that already existed at the launch */
static int s_rocketCounter;   /* v0.6 0x1825a8 */
static FxEntity s_rocket;     /* v0.6 0x182660 */
static uint32_t s_stampBot;   /* v0.6 0x1825f4: frame of the last Triggerbot shot */

#ifdef GUNMODE_BULLETS_TEST
void gunmode_bullets_reset(void)
{
	for (int i = 0; i < 8; ++i) s_seen[i] = 0;
	s_rocketCounter = 0;
	s_rocket = (FxEntity){{0, 0}};
	s_stampBot = 0;
}
int gunmode_bullets_rocket_counter(void) { return s_rocketCounter; }
FxEntity gunmode_bullets_rocket_handle(void) { return s_rocket; }
uint32_t gunmode_bullets_triggerbot_stamp(void) { return s_stampBot; }
#endif

static float as_float(uint32_t bits)
{
	union {
		uint32_t u;
		float f;
	} v = {.u = bits};
	return v.f;
}

int gunmode_bullets_active(void)
{
	return g_weapon.tenfoldBullets || g_weapon.guidedRocket || g_weapon.triggerbot || s_rocketCounter;
}

uint32_t gunmode_bullets_filter(float dist2, uint32_t held, uint32_t flags, int inVehicle)
{
	if (flags & K_FILTER_NEVER) return 0;
	if (flags & K_FILTER_NEAR) {
		if (!(dist2 > K_FAR_MIN2)) return 0; /* vucomiss / jbe: also refuses a NaN */
		if (inVehicle) return 0;
	}
	return held;
}

/* FUN_0019cf1d (.text 0x9cf1d..0x9cf9a): shoot one bullet of `hash` from `from` to `to`, owned by `ped`. */
static void shoot(FxEntity ped, FxVec3 from, FxVec3 to, uint32_t hash, uint32_t damage)
{
	const uint64_t args[12] = {fx_xy(from.x, from.y), fx_float(from.z), fx_xy(to.x, to.y), fx_float(to.z), damage, 1,
	                           hash, ped.slot[0], ped.slot[1], 1, K_MINUS_ONE, 1};
	fx_native(H_BULLET, args, 12, 0);
}

/* FUN_0015c1d8 (.text 0x5c1d8..0x5c22c): both handle pools can take 0x200 more entries. */
static int handle_pool_room(void)
{
	const uintptr_t a = (uintptr_t)fx_read64(A_HANDLE_POOL_A), b = (uintptr_t)fx_read64(A_HANDLE_POOL_B);
	return gunmode_aim_pointer_ok(a) && gunmode_aim_pointer_ok(b) && fx_read32(a + 0x10) + K_POOL_ROOM < fx_read32(a + 0xc) &&
	       fx_read32(b + 0x10) + K_POOL_ROOM < fx_read32(b + 0xc);
}

/* FUN_0015ce1b (.text 0x5ce1b..0x5ce76): object -> Entity through game 0xc962f0, flag 0 first, flag 2 only while
 * the handle pools have room. A zero handle comes back when the object is gone. */
static FxEntity object_handle(uintptr_t obj)
{
	FxEntity e = {{0, 0}};
	if (!obj || !fx_read64(obj + 0x20)) return e;
	uint64_t a[3] = {obj, (uintptr_t)&e, 0};
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	if (!(e.slot[0] | e.slot[1]) && handle_pool_room()) {
		a[2] = 2;
		fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	}
	return e;
}

/* FUN_0019d1d1 (.text 0x9d1d1..0x9d301): walk the first 256 slots of the owned-projectile pool. Entries that are
 * live, type 4, not flagged 0x20 and owned by the player ped id are, with mark set, put in the seen-set; without,
 * the first one that is not in the seen-set and within 20 m (xy) of pos is returned (its object, else 0). */
static uintptr_t owned_projectile(uintptr_t player, FxVec3 pos, int mark)
{
	const uintptr_t pool = (uintptr_t)fx_read64(A_PROJECTILE_POOL);
	if (!gunmode_aim_pointer_ok(pool)) return 0;
	const uintptr_t flags = (uintptr_t)fx_read64(pool + 0x20);
	if (!flags) return 0;
	uint32_t count = fx_read32(pool + 0xc);
	if (count > K_POOL_LIMIT) count = K_POOL_LIMIT;
	const uint32_t owner = player ? fx_read32(player + 0x9c) : 0u;
	const uintptr_t base = (uintptr_t)fx_read64(pool);
	const uintptr_t stride = fx_read32(pool + 8);
	for (uint32_t i = 0; i < count; ++i) {
		if (~fx_read32(flags + (uintptr_t)i * 4u) & 0x1ffffu) continue;
		const uintptr_t entry = base + stride * i;
		const uintptr_t obj = (uintptr_t)(fx_read64(entry + 8) & ~(uint64_t)0xf);
		if (!obj || (fx_read32(obj + 0x30) & 0xffu) != K_OBJECT_TYPE) continue;
		if (fx_read32(entry + 0x20) & K_ENTRY_SKIP) continue;
		if (fx_read32(entry + 0x2c) != owner) continue;
		if (mark) {
			s_seen[i >> 5] |= (uint32_t)1 << (i & 31u);
			continue;
		}
		if (s_seen[i >> 5] >> (i & 31u) & 1u) continue;
		const uint32_t cells = fx_read32(obj + 0x7c); /* int16 +0x7c, int16 +0x7e */
		const float x = K_SECTOR * (float)(int16_t)(cells & 0xffffu) + as_float(fx_read32(obj + 0x70));
		const float y = K_SECTOR * (float)(int16_t)(cells >> 16) + as_float(fx_read32(obj + 0x74));
		const float dx = x - pos.x, dy = y - pos.y;
		if (K_SEARCH_RADIUS2 > dy * dy + dx * dx) return obj;
	}
	return 0;
}

void gunmode_bullets_early(const GunmodeAimFrame* f)
{
	if (!g_weapon.guidedRocket) s_rocketCounter = 0;                       /* 0x96624..0x9662d: row off clears the counter */
	if (!g_weapon.triggerbot || !f->l2Window) return;                     /* 0x969ac, 0x969b5 */
	if (f->frame - s_stampBot < K_TRIGGERBOT_SPACING) return;             /* 0x969c2..0x969d1 */
	FxVec3 point;
	if (!gunmode_aim_find(f->cam, f->dir, f->ped, 0, as_float(K_TRIGGERBOT_DOT_BITS), &point)) return; /* 0x969ff */
	const float dx = point.x - f->pos.x, dy = point.y - f->pos.y, dz = point.z - f->pos.z; /* 0x96a1d..0x96a40 */
	const uint32_t hash = gunmode_bullets_filter(dz * dz + dy * dy + dx * dx, f->held, f->heldFlags, f->inVehicle);
	if (!hash) return;                                                    /* 0x96a45..0x96a4c */
	shoot(f->ped, f->aimStart, point, hash, K_TRIGGERBOT_DAMAGE);         /* 0x96a66 */
	s_stampBot = f->frame;                                                /* 0x96a6b */
}

void gunmode_bullets_mid(const GunmodeAimFrame* f)
{
	if (!s_rocketCounter) return;                                         /* 0x97498 */
	if (gunmode_aim_resolve(s_rocket)) {                                  /* 0x974a5..0x974b1 */
		if (--s_rocketCounter == 0) return;                               /* 0x974ba */
		FxVec3 at;
		if (!fx_coords(s_rocket, &at)) {                                  /* FUN_0016af25 */
			s_rocketCounter = 0;                                          /* 0x975ed */
			return;
		}
		const float tx = K_ROCKET_REACH * f->dir.x + f->cam.x;            /* 0x97512..0x97524 */
		const float ty = K_ROCKET_REACH * f->dir.y + f->cam.y;
		const float tz = K_ROCKET_REACH * f->dir.z + f->cam.z;
		const float dx = tx - at.x, dy = ty - at.y, dz = tz - at.z;
		const float length = gunmode_aim_sqrt(dz * dz + dx * dx + dy * dy) + K_NORMALISE_EPS; /* 0x97553..0x97557 */
		const float vx = dx / length * K_ROCKET_SPEED, vy = dy / length * K_ROCKET_SPEED,
		            vz = dz / length * K_ROCKET_SPEED;                    /* 0x9755f..0x97573 */
		const uint64_t velocity[4] = {s_rocket.slot[0], s_rocket.slot[1], fx_xy(vx, vy), fx_float(vz)};
		fx_native(H_SET_VELOCITY, velocity, 4, 0);                        /* FUN_0016c56f, flag 0 */
		return;
	}
	if (s_rocket.slot[0] | s_rocket.slot[1]) {                            /* 0x9757e..0x9758c: it was there, it is gone */
		s_rocketCounter = 0;
		return;
	}
	const uintptr_t obj = owned_projectile(f->player, f->pos, 0);          /* 0x9758e..0x9759e */
	s_rocket = object_handle(obj);                                        /* 0x975a3..0x975ad: FUN_0015ce1b */
	const int before = s_rocketCounter--;                                 /* 0x975b2..0x975c0 */
	if (before > (int)(g_patchesFps ? K_SEARCH_END_HI : K_SEARCH_END_LO)) return; /* 0x975d2..0x975d7 */
	if (s_rocket.slot[0] | s_rocket.slot[1]) return;                      /* 0x975d9..0x975eb */
	s_rocketCounter = 0;                                                  /* 0x975ed: nothing found in time */
}

void gunmode_bullets_shot(const GunmodeAimFrame* f)
{
	if (!g_weapon.tenfoldBullets) return;                                 /* 0x97d7b */
	const uint32_t hash = gunmode_bullets_filter(f->dist2, f->held, f->heldFlags, f->inVehicle); /* 0x97d91 */
	if (!hash) return;                                                    /* 0x97d96 */
	const float dx = f->laserEnd.x - f->aimStart.x, dy = f->laserEnd.y - f->aimStart.y,
	            dz = f->laserEnd.z - f->aimStart.z;                       /* 0x97dad..0x97dd2 */
	const float spread = gunmode_aim_sqrt(dz * dz + (dx * dx + dy * dy)) * K_SPREAD_SCALE / K_SPREAD_DIV; /* 0x97ddf..0x97deb */
	for (int pass = 0; pass < K_TENFOLD_PASSES; ++pass) {                 /* 0x97e28 */
		const int32_t a = (int32_t)gunmode_rng(K_SPREAD_RANGE) - K_SPREAD_CENTRE; /* 0x97e37 */
		const int32_t b = (int32_t)gunmode_rng(K_SPREAD_RANGE) - K_SPREAD_CENTRE; /* 0x97e44 */
		const int32_t c = (int32_t)gunmode_rng(K_SPREAD_RANGE) - K_SPREAD_CENTRE; /* 0x97e7b */
		const FxVec3 target = {(float)a * spread + f->laserEnd.x, (float)b * spread + f->laserEnd.y,
		                       (float)c * spread + f->laserEnd.z};        /* 0x97e6d..0x97eab */
		shoot(f->ped, f->aimStart, target, hash, K_TENFOLD_DAMAGE);       /* 0x97eb3 */
	}
}

void gunmode_bullets_launch(const GunmodeAimFrame* f)
{
	/* 0x984b9: cmpb $0, -0xd8(%rbp); je 0x98a0d: only a recorded shot gets here, a Gun mode fire alone does not */
	if (!f->shotFlag) return;
	/* 0x988d3..0x98903: row on, no rocket in flight, on foot, and the hit more than 10 m away */
	if (!g_weapon.guidedRocket || s_rocketCounter || f->vehicleObj || !(f->dist2 > K_FAR_MIN2)) return;
	const uint64_t asset[1] = {K_ROCKET_ASSET};
	if (!fx_call(A_ASSET_LOOKUP, asset, 1) || g_weapon.bulletType || g_weapon.airstrikeGun ||
	    (f->heldFlags & K_LAUNCH_BLOCK_FLAGS)) { /* 0x9890f..0x9893a */
		fx_sound_fail();                                                  /* 0x98940: FUN_0015c645(6) */
		return;
	}
	for (int i = 0; i < 8; ++i) s_seen[i] = 0;                            /* 0x98a21..0x98a36 */
	(void)owned_projectile(f->player, f->pos, 1);                         /* 0x98a49: FUN_0019d1d1(.., 1) */
	shoot(f->ped, f->aimStart, f->laserEnd, K_ROCKET_ASSET, K_ROCKET_DAMAGE); /* 0x98a69 */
	s_rocketCounter = (int)(g_patchesFps ? K_ROCKET_LIFE_HI : K_ROCKET_LIFE_LO); /* 0x98a6e..0x98a86 */
	s_rocket = (FxEntity){{0, 0}};                                        /* 0x98a8c */
}
