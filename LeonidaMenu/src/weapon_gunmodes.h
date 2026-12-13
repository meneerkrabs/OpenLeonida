#ifndef LEONIDA_WEAPON_GUNMODES_H
#define LEONIDA_WEAPON_GUNMODES_H

/* Weapon > Gun modes and aim (kWeaponGunModes, the 11 rows of docs/v06-worklist.csv with
 * page = kWeaponGunModes). Transcription of the v0.6 menu-ELF per-frame weapon block
 * .text 0x95f54..0x98a1e plus its helpers 0x9cba9, 0x9cec4, 0x9cf1d, 0x9d04b, 0x9cf9b, 0x5b635,
 * 0x5b90e. Handler addresses = v0.6 dispatcher address + 0x400000.
 *
 * NOT WIRED: no tick calls this yet (hooks/pad/items are frozen). A caller builds one GmFrame per
 * tick, derives the shared gates (shoot gate, aim latch, shot window) once and then calls the row
 * functions in v0.6 order. gm_blocker() names what still blocks each row.
 *
 * The v0.6 state words are named after their .bss address (0x1825xx): the port keeps them in
 * file-static variables of weapon_gunmodes.c; gm_reset() clears them. */
#include <stdint.h>
#include "fx.h"

enum { /* docs/v06-worklist.csv order */
	GM_ROW_TENFOLD,       /* 0x195f54          Tenfold bullets                  */
	GM_ROW_GUIDED,        /* 0x96624;0x988d9   Guided rocket                    */
	GM_ROW_DISPATCH,      /* 0x960b1           Gun mode                         */
	GM_ROW_PROP,          /* 0x98b5e;0x98b7a   Objects: prop #                  */
	GM_ROW_TRIGGER,       /* 0x9670f;0x969b5   Triggerbot (aim)                 */
	GM_ROW_SNAP,          /* 0x9671b;0x96a84   Aim snap                         */
	GM_ROW_LASER,         /* 0x96c78;0x96f25   Laser sight (L2)                 */
	GM_ROW_LASER_COLOUR,  /* 0x96f2e;0x96f39   Laser colour                     */
	GM_ROW_IMPACT,        /* 0x195f54;0x19d04b Impact FX                        */
	GM_ROW_FLAME,         /* 0x960e5;0x96310   Flamethrower (R2)                */
	GM_ROW_FIREWORK,      /* 0x195f54;0x19d04b Firework muzzle                  */
	GM_ROWS
};

/* One tick's world state (v0.6 locals: -0xc0 P, -0xe4 C, -0xb0 F, -0x1d0 muzzle, -0x1f0 E, -0x120 hit). */
typedef struct GmFrame {
	FxEntity ped;
	FxVec3 pos;      /* P: player coordinates, GET_ENTITY_COORDS {ped, 1}                */
	FxVec3 cam;      /* C: camera origin, native 0x6f1b410                                */
	FxVec3 fwd;      /* F: camera forward, game memory 0xdc26980                          */
	FxVec3 muzzle;   /* P + 1.2 F, z + 0.6 (.text 0x967e0..0x96846)                        */
	FxVec3 end;      /* E: ray hit point, else C + 300 F (.text 0x96c85..0x96d2f)          */
	FxVec3 hit;      /* ray hit point                                                      */
	uintptr_t ped_obj;   /* FUN_0015bae8(ped), -0x1a0 */
	uintptr_t veh_obj;   /* FUN_0015bae8(vehicle of ped), -0x68 */
	int have_hit;    /* ray wrapper 0x5ebd4: status == 2 && hit flag                       */
	float dist2;     /* |hit - P|^2, 1e9 without a hit (-0x2c, .text 0x97bc4..0x97c09)     */
} GmFrame;

/* ---- shared pieces ---- */
void gm_reset(void);
uint32_t gm_rand(uint32_t n);                 /* FUN_00164185: xorshift32, seed 0x9e3779b9, x % n (0 when n == 0) */
uint8_t gm_weapon_flags(uint32_t hash);       /* FUN_0019cba9: kWeaponList flags (+0x19), default 0x10            */
uint32_t gm_held_hash(FxEntity ped);          /* FUN_0015c18a: native 0x717d7e0, 5 slots {ped, &hash, ped}        */
int gm_in_vehicle(FxEntity ped);              /* FUN_0016e7f8: GET_VEHICLE_PED_IS_IN {ped, 0}, 3 slots            */
int gm_shooting(FxEntity ped);                /* FUN_0019cbe9 @0x960a4: native 0x70392e0, 2 slots, bit 0           */
uint32_t gm_weapon_filter(FxEntity ped, float dist2); /* FUN_0019cec4: hash, or 0 when the weapon is excluded      */
void gm_projectile(FxEntity ped, FxVec3 start, FxVec3 end, uint32_t asset, uint32_t damage); /* FUN_0019cf1d, 12 slots */
int gm_frame_build(GmFrame* f, int need_ray); /* 0 without a player ped                                           */
float gm_heading(float y, float x);           /* FUN_0015b90e: the atan2 polynomial                                */

/* Gates derived once per tick (v0.6 .text 0x96029..0x96753). */
int gm_aim_latch(uint32_t frame, uint32_t pad, uint8_t flags, int menu_open, int in_vehicle);
int gm_vehicle_aiming(void);                  /* 0x96032: native 0x707db30 {0, 0}, bit 0                          */
int gm_aim_edge(int latch);                   /* 0x1825b0: latch rising edge                                      */
int gm_shoot_gate(int shooting, int menu_open, int in_vehicle, uint32_t pad, uint8_t flags); /* -0xa0, 0x960da..0x96ba7 */
int gm_shot_window(uint32_t frame, int shooting); /* -0xd8: >= 8 frames since the last window (0x1825f0)           */

/* Row 0, Tenfold bullets: nine extra projectiles per shot window. Returns the number fired. */
int gm_tenfold_fire(const GmFrame* f, int window);

/* Row 1, Guided rocket. */
int gm_guided_spawn(const GmFrame* f, int window); /* 1 fired, 0 gated, -1 denied (v0.6 plays the error tone 0x5c645(6)) */
void gm_guided_set_handle(FxEntity rocket);   /* BLOCKER feed for FUN_0019d1d1                                    */
void gm_guided_steer(const GmFrame* f);       /* .text 0x97498..0x975ed                                           */
void gm_guided_idle(void);                    /* .text 0x96624: the word off clears the timer                      */
int gm_guided_timer(void);

/* Row 2, Gun mode dispatcher. mode = the Gun mode word, 1 Delete .. 13 Speed (aim). */
typedef struct GmModeState { int grapple_timer; int tether_state; } GmModeState; /* 0x1825a4, 0x1825ac */
int gm_mode_arm(int mode, int shoot_gate, uint32_t frame);      /* -0x100: the mode on a shot or every 8th held frame, else 0 */
int gm_mode_cleanup(int mode, int latch, GmModeState* st);      /* 1 = the 0x80-byte magnet list at 0x182690 is wiped */
typedef struct GmChoiceCall { uint8_t mode; uint8_t slots; uint32_t handler; } GmChoiceCall;
extern const GmChoiceCall kGmChoiceCalls[];
extern const int kGmChoiceCallCount;
const char* gm_mode_name(int mode);
void gm_mode_revive(FxEntity ent, int extra);   /* mode 3: .text 0x98141..0x981d7                                    */
void gm_mode_repair(FxEntity ent);              /* mode 4: .text 0x981fa..0x98209                                    */
void gm_mode_doors(FxEntity ent);               /* mode 8: .text 0x98741..0x98767                                    */
int gm_speed_aim(FxEntity ent, int* kmh, int* mph); /* mode 13: .text 0x96da2..0x96dfa                              */

/* Row 3, Objects mode prop table (.rodata 0xfb260, 49 entries, names at 0xfafe0). */
typedef struct GmProp { uint64_t hash; const char* name; } GmProp;
#define GM_PROP_COUNT 49
extern const GmProp kGmProps[GM_PROP_COUNT];
int gm_prop_index(int word);                   /* 1..49 -> word-1, anything else gm_rand(49)                      */
const GmProp* gm_prop_pick(int mode, int word); /* NULL unless mode == 10 (Objects)                               */
void gm_prop_throw(const GmFrame* f, float pos[3], float vel[3]); /* .text 0x98c43..0x98cb0                       */

/* Rows 4 and 5, Triggerbot and Aim snap. aim = the finder result (BLOCKER: FUN_0019cc13), NULL = no target. */
int gm_triggerbot_fire(const GmFrame* f, uint32_t frame, int latch, const FxVec3* aim);
int gm_snap_write(const GmFrame* f, int aim_edge, const FxVec3* aim, int have_obj, float m50, float m54);

/* Rows 6 and 7, Laser sight and colour. */
typedef struct GmLaser { int active; FxVec3 start, end; int palette; uint8_t rgb[3]; uint8_t alpha; } GmLaser;
int gm_weapon_origin(const GmFrame* f, int latch, int edge, uint32_t frame, int flame_held, FxVec3* out); /* 0x96e60..0x96f20 */
int gm_laser_tick(const GmFrame* f, int latch, const FxVec3* origin, GmLaser* out);
int gm_laser_palette(int word);                /* the byte of .rodata 0xd4708 (word > 7 -> entry 0)                */
void gm_laser_pack(int word, const float p[5], uint64_t slots[10]); /* FUN_0015b635: native 0x6f7f960, 10 slots */
extern const uint8_t kGmLaserPalette[8];
extern const uint8_t kGmLaserRgb[9][3];

/* Rows 8 and 10, particle assets (FUN_0019d04b lifecycle via 0x5d01a). */
extern const uint32_t kGmImpactAssets[12][2];  /* .rodata 0x1022d0: {asset, effect} per Impact FX word             */
void gm_ptfx(uint32_t asset, uint32_t effect, FxVec3 pos, float rx, float ry, float scale, uint32_t frame);
int gm_impact_fx(const GmFrame* f, int window, uint32_t frame);
int gm_firework_muzzle(const GmFrame* f, int window, uint32_t frame);

/* Row 9, Flamethrower. Returns the pad bits to hide from the game (0x200 = R2) and fires the trigger
 * native while R2 is held. */
uint32_t gm_flame_tick(int menu_open, int in_vehicle, uint32_t pad, uint32_t aim_state, int* held);
void gm_set_target_valid(int (*fn)(uintptr_t obj, FxEntity ped)); /* FUN_0019d113 hook (BLOCKER: class helpers) */
int gm_flame_effects(const GmFrame* f, uint32_t frame, const FxVec3* origin); /* 0x96f62..0x97186: returns calls issued */

/* Named blocker per row ("" when nothing blocks the transcribed part). */
const char* gm_blocker(int row);
int gm_row_count(void);

#endif
