#ifndef OL_ANIM_CLIPS_H
#define OL_ANIM_CLIPS_H
/* Clip lookup in a loaded animation dictionary: a port of v0.6 FUN_00172a60 (dictionary object by hash),
 * FUN_00172bee (list its clip hashes), FUN_00175470 (contains) and FUN_00172ea3 (pick the clip to play).
 *
 * The core is pure: it walks whatever AnimClipStore describes, so host tests run it on synthetic memory.
 * anim_clips_game.c fills the store from the nine game globals v0.6 reads. */
#include <stdint.h>

typedef struct AnimClipStore {
	uint32_t alias_size;       /* power of two, else the alias table is skipped */
	const uint32_t* alias;     /* pairs {hash, replacement}, open addressing, 0 = empty */
	uint32_t bucket_count;
	const int32_t* buckets;    /* hash % bucket_count -> entry index, -1 = end */
	const uint8_t* entries;    /* 12-byte entries {u32 hash, u32 slot, i32 next} */
	const uint8_t* used;       /* bitmap of live pool slots */
	uint32_t pool_count;
	const uint8_t* pool;       /* pool_count records of `stride` bytes; the first qword is the dictionary object */
	uint32_t stride;
} AnimClipStore;

/* Dictionary object for the hash, 0 when it is not loaded. */
const uint8_t* anim_clips_dict(const AnimClipStore* store, uint32_t dict);
/* Writes up to `max` clip hashes and returns how many the dictionary has (at most 0x1000 are walked). */
int anim_clips_list(const uint8_t* dict_object, uint32_t* out, int max);
int anim_clips_has(const uint8_t* dict_object, uint32_t clip);
/* v0.6 FUN_00172ea3. *clip == 0 picks "base" when present, else the first clip. 1 = *clip may be played. */
int anim_clips_resolve(const AnimClipStore* store, uint32_t dict, uint32_t* clip);

#endif
