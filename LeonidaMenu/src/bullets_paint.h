#ifndef LEONIDA_BULLETS_PAINT_H
#define LEONIDA_BULLETS_PAINT_H

/* kWeaponBullets (4 open rows) and Paint (4 open rows) of docs/v06-worklist.csv, transcribed from the v0.6
 * menu-ELF (leonida06-menu.elf). Handler addresses = v0.6 dispatcher immediate + 0x400000; plain game calls
 * and raw reads carry no bias. NOT WIRED: no tick calls this. bp_blocker() names what still blocks a row.
 * Own file set: nothing here edits or links an existing module (GmFrame is only used as a struct). */
#include <stdint.h>
#include "fx.h"
#include "weapon_gunmodes.h" /* GmFrame only */

enum { /* docs/v06-worklist.csv order */
	BP_ROW_NO_EXPL_FX,    /* kWeaponBullets  No explosion effects        .text 0x20a66;0x20e45 */
	BP_ROW_NO_EXPL_SHAKE, /* kWeaponBullets  No explosion camera shake   .text 0x20a7a;0x20e45 */
	BP_ROW_FIRE_AMMO,     /* kWeaponBullets  Fire ammo                   .text 0x195f54;0x19d113 (0x97c57..0x97cf6) */
	BP_ROW_BULLET_TYPE,   /* kWeaponBullets  Bullet type                 .text 0x984c6..0x98916 */
	BP_ROW_PAINT_TYPES,   /* Paint  page 41 arg 114 */
	BP_ROW_RESPRAY,       /* Paint  page 41 arg 115 */
	BP_ROW_WRAPS,         /* Paint  page 41 arg 84  */
	BP_ROW_BODY_TRIM,     /* Paint  page 41 arg 116 */
	BP_ROWS
};
const char* bp_blocker(int row); /* "" when nothing blocks the transcribed part */
int bp_row_count(void);

/* ---- rows 0, 1: explosion table (.text 0x20a55..0x20f24) ----
 * The game keeps its explosion table at the pointer in 0xdb455f0 (u16 count at 0xdb455f8); every entry is 0xc0
 * bytes. Effects = field +0xac, shake = field +0x70 (byte table .rodata 0x1024d9). v0.6 zeroes the field of every
 * entry plus one dummy entry (0xdb45650) while the row is on and writes the saved value back when it goes off. */
typedef struct BpExpl {
	uint64_t base;       /* 0x184a28: the table pointer the backups belong to    */
	uint32_t count;      /* 0x184a30                                              */
	uint8_t prev[2];     /* 0x184a34 (effects) / 0x184a35 (shake): applied flags */
	uint32_t bk[2][128]; /* 0x184a38 + flag * 0x200: the original field, entry i  */
} BpExpl;
/* One tick with the two menu words (0x184a20 effects, 0x184a24 shake). Returns the field writes issued
 * (0 with a table that fails the pointer / count 1..127 check, or when nothing changed). */
int bp_expl_tick(BpExpl* s, int fx_word, int shake_word);

/* ---- row 2: Fire ammo (.text 0x97c57..0x97cf6, helper FUN_0019d113 = .text 0x9d113) ---- */
int bp_obj_ok(uintptr_t obj);                         /* type 2: 0x65cc8, type 3: 0x5c049 (plain 0x422430 / 0x4226d0 / 0x897140) */
int bp_obj_excluded(uintptr_t obj, FxEntity ped);     /* .text 0x6b1a8: 1 = the ped itself, a flagged ped (0x5bfc3), a protected model or the 0x707c390 entity */
int bp_target_valid(uintptr_t obj, FxEntity ped);     /* FUN_0019d113: 1 = this hit object may be hit */
/* The hit object after the 0x96d4c..0x96d68 filter: 0 without a ray hit or when it is the ped / its vehicle. */
uintptr_t bp_hit_object(const GmFrame* f, FxEntity hit, uintptr_t* raw); /* raw = the unfiltered object (-0x38), may be NULL */
/* Entity branch (0x97c57): ignites the hit entity, 5 slots {hit, 1.0f, 0, 0}. 1 = issued. */
int bp_fire_ammo_entity(const GmFrame* f, FxEntity hit, int window, int word);
/* Ground branch (0x97cac): explosion type 2 at the hit when it is more than 5 m away (dist2 > 25), 9 slots. */
int bp_fire_ammo_ground(const GmFrame* f, FxEntity hit, int window, int word);

/* ---- row 3: Bullet type (.text 0x984c6..0x98916) ---- */
extern const uint32_t kBpBulletAsset[6]; /* .rodata 0x102330: type 1..5 (entry 0 unused) */
/* 1 projectile fired, 0 gated, -1 asset lookup failed (v0.6 plays the refusal tone 6). The weapon's own bullet is
 * not replaced: this is an extra projectile (damage 30) fired from the muzzle to the end point. */
int bp_bullet_type(const GmFrame* f, int window, int type);

/* tables read back by the tests */
extern const uint8_t kBpExplField[2];          /* .rodata 0x1024d9 */
extern const uint8_t kBpPedFlagBits[3];        /* .rodata 0xfce40 */
extern const uint64_t kBpProtectedModel[2];    /* .text 0x6b231 / 0x6b240 */
extern const uint32_t kBpNoRemove[10];         /* .rodata 0xfc130 */

/* ---- rows 4..7: Paint category pages ----
 * The page-41 argument is the row index in the v0.6 category table (.rodata 0xfa250, 117 rows of
 * {hash u32, name_off u16 (+0x105830), group u8, kind u8}). */
typedef struct BpCat { uint32_t hash; uint16_t name_off; uint8_t group, kind; const char* name; } BpCat;
#define BP_CAT_NAME_BASE 0x105830u
const BpCat* bp_paint_cat(int arg);                   /* 84, 114, 115, 116 -> the row; anything else NULL */
int bp_paint_row_arg(int row);                        /* BP_ROW_PAINT_TYPES.. -> the page-41 arg, -1 otherwise */
int bp_paint_removable(int arg);                      /* 0x14378..0x1439d: group != 0, kind & 7 == 0, hash not in .rodata 0xfc130 */
int bp_paint_undo_recorded(int arg);                  /* 0x1414a: only arg <= 0x6e enters the undo list (0x6d40c) */
uint32_t bp_paint_token(uintptr_t data, uint32_t hash); /* .text 0x13fb5..0x14008: installed token of a category (last match wins, 0 = none) */
/* .text 0x14141..0x141a8: nothing when the installed token already is `want`; else remove (only when one is
 * installed) and add, 3 slots {veh, token}. Returns natives issued, -1 for an unknown arg / no vehicle data. */
int bp_paint_apply(FxEntity veh, int arg, uint32_t want);

#endif
