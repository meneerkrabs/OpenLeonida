#ifndef LEONIDA_MISC_EXTRA_H
#define LEONIDA_MISC_EXTRA_H

/* 14 open rows of docs/v06-worklist.csv: kWeaponBullets (4), Paint (4), Spawn Options Menu (3), kFunNearby (3).
 * Faithful transcription of the v0.6 menu-ELF (leonida06-menu.elf); handler addresses = v0.6 dispatcher
 * address + 0x400000, plain calls and raw reads carry no bias. NOT WIRED: no tick calls this yet. Rows whose
 * game-side building block is missing stay inert and name it (me_blocker()). See misc_extra.c. */
#include <stdint.h>
#include "fx.h"
#include "weapon_gunmodes.h" /* GmFrame only (no link dependency) */

enum { /* docs/v06-worklist.csv order */
	ME_ROW_NO_EXPL_FX,     /* kWeaponBullets  No explosion effects            .text 0x20a66;0x20e45 */
	ME_ROW_NO_EXPL_SHAKE,  /* kWeaponBullets  No explosion camera shake       .text 0x20a7a;0x20e45 */
	ME_ROW_FIRE_AMMO,      /* kWeaponBullets  Fire ammo (hit point burns)     .text 0x195f54;0x19d113 */
	ME_ROW_BULLET_TYPE,    /* kWeaponBullets  Bullet type                     .text 0x984c6;0x98916 */
	ME_ROW_PAINT_TYPES,    /* Paint  arg 114 */
	ME_ROW_RESPRAY,        /* Paint  arg 115 */
	ME_ROW_WRAPS,          /* Paint  arg 84  */
	ME_ROW_BODY_TRIM,      /* Paint  arg 116 */
	ME_ROW_AIR_SPAWN,      /* Spawn Options Menu  Aircraft spawn in the air   .text 0x6034 */
	ME_ROW_RANDOM_STYLE,   /* Spawn Options Menu  Random style                .text 0x16ec6 */
	ME_ROW_SPAWN_CUSTOM,   /* Spawn Options Menu  Spawn customized            .text 0x16ee6 */
	ME_ROW_STRIP_NEAREST,  /* kFunNearby  action 52/8   */
	ME_ROW_STRIP_NEARBY,   /* kFunNearby  action 52/11  */
	ME_ROW_STRIP_LOOP,     /* kFunNearby  global 0x13cf10 */
	ME_ROWS
};

/* Named blocker per row, "" when nothing blocks the transcribed part. */
const char* me_blocker(int row);

/* ---- rows 0, 1: explosion table (.text 0x20a55..0x20f24) ---- */
typedef struct MeExpl { /* v0.6 .bss 0x184a28..: saved table pointer, count, applied flags, backups */
	uint64_t base;      /* 0x184a28 */
	uint32_t count;     /* 0x184a30 */
	uint8_t prev[2];    /* 0x184a34 (effects) / 0x184a35 (shake) */
	uint32_t bk[2][128]; /* 0x184a38 + flag * 0x200: the original field per entry (index = entry, + 1 dummy) */
} MeExpl;
/* One tick. fx_off / shake_off = the two menu words (0x184a20 / 0x184a24). Returns the field writes issued.
 * Zeroes entry+0xac (effects) / entry+0x70 (shake) of every explosion-table entry and puts them back. */
int me_expl_tick(MeExpl* s, int fx_off, int shake_off);

/* ---- row 2: Fire ammo (.text 0x97c57..0x97cf6, FUN_0019d113) ---- */
int me_target_valid(uintptr_t obj, FxEntity ped);  /* FUN_0019d113: 1 = this hit object may be hit */
/* Entity branch (inside the shot window): ignites the hit entity. 1 = native issued. hit = ray entity handle. */
int me_fire_ammo_entity(const GmFrame* f, FxEntity hit, int window, int enabled);
/* Ground branch: explosion type 2 at the hit point when the hit is > 5 m away. hit_obj 0 = ground. 1 = issued. */
int me_fire_ammo_ground(const GmFrame* f, uintptr_t hit_obj, int window, int enabled);

/* ---- row 3: Bullet type (.text 0x984c6..0x98916) ---- */
extern const uint32_t kMeBulletAsset[6]; /* .rodata 0x102330: type 0..5 (0 unused) */
/* 1 projectile fired, 0 gated, -1 asset lookup failed (v0.6 plays the refusal tone 6). Also: bulletType != 0 makes
 * the Guided rocket spawn refuse (.text 0x98916), nothing is replaced. */
int me_bullet_type(const GmFrame* f, int window, int type);

/* ---- rows 4..7: Paint category pages ----
 * The v0.6 category table (.rodata 0xfa250, 117 rows of {hash u32, name_off u16, group u8, kind u8}) has the 111 rows
 * of the open kVehCat (tables/decoded.c, identical) plus rows 111..116. The Paint arguments 84/114/115/116 ARE the
 * row indices of that table; the open table stops at 110, so 114..116 do not exist there. */
typedef struct MeCat { uint32_t hash; uint16_t name_off; uint8_t group, kind; } MeCat;
#define ME_CAT_COUNT 117
extern const MeCat kMeCat[ME_CAT_COUNT];
const MeCat* me_paint_cat(int arg);                 /* arg 84, 114, 115, 116 -> its row; anything else NULL */
const char* me_paint_cat_name(int arg);             /* "Livery", "Paint type", "Respray", "Body trim"        */
/* .text 0x63b85..0x63bf7 (custom) / 0x15566..0x1560a (finish): token change of one category on a vehicle.
 * cur = current token (0 = none), want = target token (0 = skip). Natives issued: remove only when cur != 0, then add;
 * nothing when cur == want. Returns the number of natives issued (0..2). */
int me_item_replace(FxEntity veh, uint32_t cur, uint32_t want);

/* ---- rows 8..10: Spawn Options Menu ---- */
extern const uint64_t kMeAircraft[23];              /* kVeh entries 218..240 of the v0.6 table at .rodata 0xf1e30 */
int me_is_aircraft(uint64_t model);
/* Spawn Z (.text 0x602f..0x6054, scan 0x6327..0x6a98). below = menu word 0x13ffa8 (request flag, 0x141074): z is
 * player_z - (below ? 60.0 : 0.9). air_on = 0x1465d0, veh_flag0 = bit 0 of byte +0xd of the v0.6 vehicle row (0x13ffa4),
 * latch = 0x1465d4 (only ever cleared in the ELF). Aircraft (kVeh 218..240) get +400.0 when air_on and not veh_flag0. */
float me_spawn_z(float player_z, int below, int air_on, int veh_flag0, int latch, uint64_t model);
typedef struct MeStyleTimers { uint32_t random_due, custom_due; } MeStyleTimers; /* 0x141050 / 0x141070 */
/* On a detected spawn (.text 0x16ec6..0x16f0e): random_due = (frame + 5) | 1, custom_due = (frame + (random_on ? 90 : 5)) | 1. */
void me_style_arm(MeStyleTimers* t, uint32_t frame, int random_on, int custom_on);
/* .text 0x56d7..0x5730: bit 0 = Random style due (0x639e5 mode 0), bit 1 = Spawn customized due (mode 1). Clears the due one. */
unsigned me_style_due(MeStyleTimers* t, uint32_t frame);
void me_style_preset(FxEntity veh, uint32_t preset); /* 0x639e5 mode 0 at .text 0x63c6f: native 0x71b2df0 {veh, preset}, 3 slots */

/* ---- rows 11..13: kFunNearby strip ---- */
#define ME_STRIP_REQ_NAKED (-1)   /* wardrobe engine request, .text 0x15363 (r15 != 0xd) and 0x26a8 */
#define ME_STRIP_NEAR_R2 900.0f   /* .rodata 0xd399c: 30 m squared, .text 0x14e21 */
float me_strip_radius2(int slider);                 /* .text 0x6035a..0x6037d: slider > 150 -> 150^2 = 22500 */
int me_ped_class_ok(uintptr_t obj);                 /* model (+0x20) field +0x264 == 0xf6a70676 (.text 0x14e96, 0x61dfb) */
int me_strip_nearest(FxEntity* out);                /* action 52/8 selection: nearest ped within 30 m, type 3, class ok */
/* The removal itself is the wardrobe engine 0x5f39c(handle, -1): NOT ported. Returns its blocker, issues nothing. */
const char* me_strip_apply(FxEntity ped);

#endif
