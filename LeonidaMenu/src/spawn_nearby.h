#ifndef LEONIDA_SPAWN_NEARBY_H
#define LEONIDA_SPAWN_NEARBY_H

#include <stdint.h>

/* Vehicle > Spawn Options Menu (v0.6 p90, kVehsubSpawnOptions rows 1/3/4) and Fun > Nearby (kFunNearby rows 8/9/10):
 * faithful transcription of what the v0.6 menu-ELF does for six rows. Everything here is pure (no game access, no
 * fx.h); the game calls are only described (address, slots, lanes) for the later wiring. Every row stays inert until
 * its named blocker is gone: spawn_nearby_blocker(row). Nothing is wired into a tick. */

typedef enum {
	SN_AIRCRAFT_AIR,   /* kVehsubSpawnOptions[1] Aircraft spawn in the air */
	SN_RANDOM_STYLE,   /* kVehsubSpawnOptions[3] Random style */
	SN_SPAWN_CUSTOM,   /* kVehsubSpawnOptions[4] Spawn customized */
	SN_STRIP_NEAREST,  /* kFunNearby[8]  action 52/8  Strip nearest ped (30 m) */
	SN_STRIP_NEARBY,   /* kFunNearby[9]  action 52/11 Strip nearby peds */
	SN_STRIP_LOOP,     /* kFunNearby[10] toggle 0x13cf10 Strip everyone (loop) */
	SN_ROWS
} SnRow;

/* Named blocker of a row, 0 when it is not blocked. Non-null for all six rows today. */
const char* spawn_nearby_blocker(int row);

/* ---- natives, runtime address = v0.6 dispatcher constant + 0x400000 (verified by tools/v06_port.py --verify) ---- */
#define SN_N_STYLE_PREP 0x71a0790u   /* v0.6 0x63bb1, 3 slots {veh0, veh1, token}: first call per token, only when the saved token differs */
#define SN_N_STYLE_APPLY 0x7193a60u  /* v0.6 0x63bd2, 3 slots {veh0, veh1, token}: apply the token */
#define SN_N_STRIP_STEP 0x705c570u   /* v0.6 0x265b, 2 slots {ped0, ped1}: per-ped step of the strip consumer, result compared with 0x6f0783f5 */
#define SN_N_STRIP_PLAYER 0x707c390u /* v0.6 0x2562, 0 slots: result read by the collector 0x60300 as the origin ped (player) */

/* ---- v0.6 constants (menu-ELF .text / .rodata / .data, address in the comment) ---- */
#define SN_AIR_ZDELTA 400.0f          /* .rodata 0xd3704, loaded at .text 0x6a90 */
#define SN_AIR_TABLE_ENTRIES 327u     /* 0x1470 / 16 bytes at .rodata 0xf1e30, scan bound .text 0x6335 */
#define SN_AIR_FIRST_INDEX 218u       /* cmpl $-0x17 at .text 0x6a87 with the counter starting at -0xf1 (.text 0x6327) */
#define SN_AIR_COUNT 109u             /* entries 218..326 of the table are aircraft */
#define SN_STYLE_DELAY_RANDOM 5u      /* .text 0x16eda: frame + 5, | 1 */
#define SN_STYLE_DELAY_CUSTOM 5u      /* .text 0x16efc..0x16f07 base */
#define SN_STYLE_DELAY_CUSTOM_RANDOM 0x5au /* .text 0x16f00: +0x5a when Random style is also on */
#define SN_STYLE_CATEGORIES 117u      /* 0x3a8 / 8 bytes at .rodata 0xfa250, walked at .text 0x63b7c */
#define SN_STYLE_CACHE_BYTES 0x3b0u   /* cleared token cache at .bss 0x141218, .text 0x63a52 */
#define SN_STRIP_NEAREST_RADIUS_SQ 900.0f /* .rodata 0xd399c: (30 m)^2 */
#define SN_STRIP_RADIUS_DEFAULT 40    /* .data 0x1186ac: v0.6 Nearby radius default */
#define SN_STRIP_RADIUS_CAP 150       /* .text 0x60360: radius above 150 uses SN_STRIP_RADIUS_CAP_SQ */
#define SN_STRIP_RADIUS_CAP_SQ 22500.0f /* .rodata 0xd39c4 */
#define SN_STRIP_SCAN_MAX 0x258u      /* .text 0x603a7: 600 pool slots per collection */
#define SN_STRIP_COLLECT_MAX 32u      /* .text 0x6043a: 32 nearest peds, sorted by distance */
#define SN_STRIP_STEP_FRAMES 4u       /* .text 0x24fa: one ped every 4 frames */
#define SN_STRIP_LOOP_FRAMES 30u      /* .text 0x219c5: loop re-collects every 30 frames */
#define SN_STRIP_PED_MODEL_SKIP 0xf6a70676u /* .text 0x14e96: model-info word that the nearest scan skips */

/* Aircraft spawn in the air, v0.6 .text 0x6034..0x6a98. Returns the Z delta added to the spawn position:
 * 400.0 when the toggle (.bss 0x1465d0) is on, the busy flag .bss 0x13ffa4 is 0, the guard .bss 0x1465d4 is 0 and the
 * 64-bit model hash is one of the 109 aircraft; 0.0 in every other case. */
float spawn_nearby_aircraft_dz(uint64_t model, int toggle, int busy, int inside_guard);
uint64_t spawn_nearby_aircraft_hash(unsigned i); /* i < SN_AIR_COUNT, else 0 */

/* Random style / Spawn customized timers, v0.6 .text 0x16ec6..0x16f0e. flags: .bss 0x141210 (Random style),
 * 0x141214 (Spawn customized). Writes the two due-frames (.bss 0x141050 style, .bss 0x141070 customized). */
void spawn_nearby_style_timers(uint32_t frame, int random_style, int spawn_custom, uint32_t* due_style, uint32_t* due_custom);
/* Consumer test at .text 0x56d7/0x5703: due when timer != 0 and frame - timer is not negative. */
int spawn_nearby_style_due(uint32_t frame, uint32_t due);
/* Slot lanes of the two style natives: {veh0, veh1, token}. */
void spawn_nearby_style_args(uint64_t veh0, uint64_t veh1, uint32_t token, uint64_t args[3]);

/* Strip rows, v0.6 .text 0x60300 (collector), 0x6672/0x9337 (action 52/11), 0x14daf (action 52/8), 0x24bb (consumer). */
float spawn_nearby_strip_radius_sq(int radius_m);
int spawn_nearby_strip_loop_due(uint32_t frame, uint32_t last_collect);

#endif
