#ifndef OL_ANIM_EFFECTS_H
#define OL_ANIM_EFFECTS_H
/* Body animations on the player and on peds (Leonida v0.6 Animations Menu, action 53).
 *
 * Everything here goes through fx.h. Each native call cites its v0.6 call site in anim_effects.c; addresses in
 * those comments are v0.6 menu vaddrs (Ghidra name = vaddr + 0x100000) and RUNTIME handler addresses.
 *
 * Lifecycle of one target, as in the v0.6 tick (menu vaddr 0x1e1d7..0x1f055):
 *   play  -> _DOES_ANIM_DICT_EXIST, REQUEST_ANIM_DICT, remember the target (state LOADING)
 *   tick  -> HAS_ANIM_DICT_LOADED, at most ANIM_LOAD_TICKS polls; then the clip is resolved against the loaded
 *            dictionary (anim_clip_resolve) and TASK_PLAY_ANIM runs once (state PLAYING)
 *   stop  -> STOP_ANIM_TASK on a playing target, REMOVE_ANIM_DICT when no other target uses the dictionary */
#include "fx.h"

#define ANIM_NATIVE_REQUEST_DICT 0x70d12e0u /* tsv 5334 REQUEST_ANIM_DICT (Any dict) */
#define ANIM_NATIVE_DICT_LOADED 0x70d1940u  /* tsv 6637 HAS_ANIM_DICT_LOADED (Any dict) -> BOOL */
#define ANIM_NATIVE_DICT_EXISTS 0x70d1830u  /* tsv 6300 _DOES_ANIM_DICT_EXIST (Any dict) -> BOOL */
#define ANIM_NATIVE_REMOVE_DICT 0x70d0d30u  /* tsv 4421 REMOVE_ANIM_DICT (Any dict) */
#define ANIM_NATIVE_TASK_PLAY 0x713e140u    /* tsv 4737 TASK_PLAY_ANIM (Entity ped, Any params) */
#define ANIM_NATIVE_STOP_TASK 0x711d1c0u    /* tsv 1155 STOP_ANIM_TASK (Entity ped, Any dict, Any clip, float blend) */
#define ANIM_NATIVE_IS_PLAYING 0x6f63630u   /* tsv 2322 IS_ENTITY_PLAYING_ANIM (Entity, Any dict, Any clip, int) -> BOOL */
#define ANIM_NATIVE_PED_VEHICLE 0x6eeeb50u  /* tsv 5942 GET_VEHICLE_PED_IS_IN (Entity ped, BOOL) -> Entity */

/* TASK_PLAY_ANIM parameter block: v0.6 clears 0x98 bytes and passes the address in slot 2. */
#define ANIM_BLOCK_SIZE 0x98
#define ANIM_BLOCK_DICT 0x08    /* u32 joaat of the dictionary name */
#define ANIM_BLOCK_CLIP 0x0c    /* u32 joaat of the clip name */
#define ANIM_BLOCK_ONE_A 0x14   /* f32 1.0 */
#define ANIM_BLOCK_ONE_B 0x18   /* f32 1.0 */
#define ANIM_BLOCK_BLEND_A 0x20 /* f32 0.25 */
#define ANIM_BLOCK_BLEND_B 0x24 /* f32 0.25 */
#define ANIM_BLOCK_MINUS1 0x28  /* i32 -1 */
#define ANIM_BLOCK_LOOP 0x38    /* u64 1 = loop, 0 = play once */
#define ANIM_BLOCK_BLEND_C 0x50 /* f32 0.25 */

#define ANIM_CLIP_BASE 0x44e21c90u /* joaat("base"): v0.6's default clip, menu vaddr 0x72f15 */
#define ANIM_LOAD_TICKS 300        /* v0.6: `cmp eax,0x12c` at 0x1eac5, "anim dict %x not loaded after 300 frames" */
#define ANIM_SLOTS 32              /* v0.6 collects at most 0x20 targets (FUN_00172f7e) */

#define ANIM_PRESET_GROUPS 5
#define ANIM_PRESET_COUNT 67
#define ANIM_ACTION 53     /* v0.6 action id of every animation row */
#define ANIM_ARG_STOP 5    /* v0.6 p63 "Stop animation" = 53/5 */
#define ANIM_ARG_QUICK0 16 /* v0.6 Quick row = 53/(16 + record index), menu vaddr 0x1cd8a */

enum { ANIM_TARGET_PLAYER = 0, ANIM_TARGET_ROSTER = 1, ANIM_TARGET_NEARBY = 2 };
enum { ANIM_FREE = 0, ANIM_LOADING = 1, ANIM_PLAYING = 2 };

typedef struct AnimPreset {
	uint8_t group;      /* 0 Dances, 1 Strip club, 2 Sexy, 3 Gestures, 4 Fun */
	uint8_t v06_index;  /* record in the v0.6 table at vaddr 0xbda30 */
	uint32_t dict_hash; /* the key stored in that record */
	const char* label;
	const char* dict; /* name whose joaat is dict_hash */
} AnimPreset;
extern const AnimPreset kAnimPresets[ANIM_PRESET_COUNT];
extern const uint8_t kAnimPresetStart[ANIM_PRESET_GROUPS + 1];
/* Labels for a type-4 "Play on" row over g_animTarget (min 0, max 2), zero terminated. */
extern const char* const kAnimPlayOn[4];

/* Menu-editable settings (int32 so a MenuItem.value can point at them). */
extern int32_t g_animLoop;   /* v0.6 "Loop" toggle; this port defaults to 1 so dancers keep dancing */
extern int32_t g_animTarget; /* ANIM_TARGET_* used by anim_effects_action */
extern int32_t g_animRadius; /* metres for ANIM_TARGET_NEARBY; v0.6 "Radius (m)" default 15 */

/* joaat of the ASCII-lowercased name, the hash v0.6 feeds to every animation native. */
uint32_t anim_hash(const char* name);

/* Requests the dictionary and remembers the target. clip 0 or "" = v0.6 default clip (base, else the first clip).
 * 1 = accepted (playback starts from anim_effects_tick), 0 = refused (bad target/name, unknown dictionary, table full). */
int anim_effects_play(FxEntity target, const char* dict, const char* clip, int loop);
/* Cancels a pending request or stops the remembered animation of this target. 1 = there was one. */
int anim_effects_stop(FxEntity target);
int anim_effects_stop_all(void); /* returns how many targets were released */
void anim_effects_tick(void);
/* Quick preset `row` of `group` (order of the open pages 54..58). Returns the number of accepted targets. */
int anim_effects_quick(int group, int row, int target_mode);
void anim_effects_set_roster(const FxEntity* peds, int count);
/* v0.6 action 53: arg 5 stops everything, arg 16..82 plays that Quick record on g_animTarget. 1 = performed. */
int anim_effects_action(int32_t page, uint8_t action, int32_t arg);
int anim_effects_state(FxEntity target); /* ANIM_FREE / ANIM_LOADING / ANIM_PLAYING */
int anim_effects_active(void);           /* targets that are loading or playing */

/* Provided by anim_clips_game.c (host tests supply their own): v0.6 FUN_00172ea3. On entry *clip is the wanted clip
 * or 0; on success *clip is a clip that exists in the loaded dictionary. 0 = do not play. */
int anim_clip_resolve(uint32_t dict, uint32_t* clip);

#endif
