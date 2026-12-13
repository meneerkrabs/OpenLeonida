/* Game half of the clip lookup: binds anim_clips.c to the nine globals v0.6 reads in FUN_00172a60.
 *
 * This is the one file of the animation effect that reads game memory directly instead of going through fx.h
 * (fx.h has no memory read). It only reads. The addresses are the absolute operands of the v0.6 menu code
 * (`ds:` operands are process addresses, like the OSK status dword 0x0c7757fc; they are NOT image offsets):
 *     72a60: mov eax,DWORD PTR ds:0xea3df00      alias table size
 *     72a70: mov rcx,QWORD PTR ds:0xea3df08      alias table
 *     72ac2: mov r11d,DWORD PTR ds:0xeab7a18     bucket count
 *     72acf: mov r10,QWORD PTR ds:0xeab7a10      buckets
 *     72b03: mov r9,QWORD PTR ds:0xeab7a00       entries
 *     72b5d: mov rdi,QWORD PTR ds:0xeab79e0      used bitmap
 *     72b6c: cmp eax,DWORD PTR ds:0xeab79cc      pool count
 *     72b8a: mov rdx,QWORD PTR ds:0xeab79c0      pool
 *     72bc5: mov ecx,DWORD PTR ds:0xeab79c8      pool stride
 * They belong to PPSA38500 01.002.001, the build v0.6 and offsets.h target. Unverified on the console. */
#include "anim_clips.h"
#include "anim_effects.h"

#define GAME_ANIM_ALIAS_SIZE UINT64_C(0x0ea3df00)
#define GAME_ANIM_ALIAS UINT64_C(0x0ea3df08)
#define GAME_ANIM_BUCKET_COUNT UINT64_C(0x0eab7a18)
#define GAME_ANIM_BUCKETS UINT64_C(0x0eab7a10)
#define GAME_ANIM_ENTRIES UINT64_C(0x0eab7a00)
#define GAME_ANIM_USED UINT64_C(0x0eab79e0)
#define GAME_ANIM_POOL_COUNT UINT64_C(0x0eab79cc)
#define GAME_ANIM_POOL UINT64_C(0x0eab79c0)
#define GAME_ANIM_STRIDE UINT64_C(0x0eab79c8)

#define G32(a) (*(const volatile uint32_t*)(uintptr_t)(a))
#define GPTR(a) (*(void* const volatile*)(uintptr_t)(a))

int anim_clip_resolve(uint32_t dict, uint32_t* clip)
{
	AnimClipStore store = {
	    .alias_size = G32(GAME_ANIM_ALIAS_SIZE),
	    .alias = GPTR(GAME_ANIM_ALIAS),
	    .bucket_count = G32(GAME_ANIM_BUCKET_COUNT),
	    .buckets = GPTR(GAME_ANIM_BUCKETS),
	    .entries = GPTR(GAME_ANIM_ENTRIES),
	    .used = GPTR(GAME_ANIM_USED),
	    .pool_count = G32(GAME_ANIM_POOL_COUNT),
	    .pool = GPTR(GAME_ANIM_POOL),
	    .stride = G32(GAME_ANIM_STRIDE),
	};
	return anim_clips_resolve(&store, dict, clip);
}
