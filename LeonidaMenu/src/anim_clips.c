/* Pure port of the v0.6 clip lookup. See anim_clips.h. v0.6 menu vaddrs in the comments. */
#include "anim_clips.h"

#define CLIP_BASE 0x44e21c90u /* 0x72f15: mov esi,0x44e21c90 */

/* v0.6 guards every pointer it follows, e.g. 0x72ad7..0x72afb: aligned to 8 and inside
 * [0x10000, 0x800000000000). */
static int ok(const void* p)
{
	uintptr_t v = (uintptr_t)p;
	return !(v & 7) && (uint64_t)v - UINT64_C(0x10000) < UINT64_C(0x7fffffff0000);
}

static uint32_t rd32(const uint8_t* p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t rd64(const uint8_t* p) { return (uint64_t)rd32(p) | (uint64_t)rd32(p + 4) << 32; }

const uint8_t* anim_clips_dict(const AnimClipStore* s, uint32_t dict)
{
	/* 0x72a60..0x72abe: alias table. `popcnt ecx,eax ; cmp ecx,0x1`, then at most `size` probes of
	 * `and esi,edx ; lea r8d,[rsi+rsi*1] ; mov r9d,[rcx+r8*4]`; an empty key ends it, a match replaces the hash
	 * with `[rcx+rax*4+0x4]`. */
	if (s->alias_size && !(s->alias_size & (s->alias_size - 1)) && ok(s->alias)) {
		uint32_t mask = s->alias_size - 1, probe = dict;
		for (uint32_t left = s->alias_size; left; --left, ++probe) {
			probe &= mask;
			uint32_t key = s->alias[probe * 2];
			if (!key) break;
			if (key == dict) {
				dict = s->alias[probe * 2 + 1];
				break;
			}
		}
	}
	/* 0x72ac2..0x72b58: `div r11d ; lea rdx,[r10+rdx*4] ; mov edx,[rdx]`, chain of 12-byte entries
	 * (`imul r10d,edx,0xc`), next index at +8, at most 0x1000 steps, -1 ends the chain. */
	if (!s->bucket_count || !ok(s->buckets) || !ok(s->entries)) return 0;
	int32_t index = s->buckets[dict % s->bucket_count];
	const uint8_t* entry = 0;
	for (uint32_t steps = 0;; ++steps) {
		if (index == -1 || steps > 0xfff) return 0;
		entry = s->entries + (uint32_t)((uint32_t)index * 12u);
		if (rd32(entry) == dict) break;
		index = (int32_t)rd32(entry + 8);
	}
	/* 0x72b5a..0x72be9: slot = [entry+4] & 0x3fffff, must be below the pool count and set in the bitmap
	 * (`movzx edi,BYTE PTR [rdi+r9*1] ; bt edi,ecx`), object = qword at pool + stride * slot. */
	uint32_t raw = rd32(entry + 4), slot = raw & 0x3fffff;
	if (!s->used || slot >= s->pool_count || !ok(s->pool)) return 0;
	if (!((s->used[slot >> 3] >> (raw & 7)) & 1)) return 0;
	const uint8_t* object = (const uint8_t*)(uintptr_t)rd64(s->pool + (uint64_t)s->stride * slot);
	return ok(object) ? object : 0;
}

int anim_clips_list(const uint8_t* object, uint32_t* out, int max)
{
	/* 0x72bee..0x72c7c: bucket array at +0x48, bucket count at +0x50 (`cmp edi,0x10001 ; setae`), every bucket a
	 * chain of nodes {u32 clip at +0, next at +0x10}; `cmp rax,0x1000 ; jge` stops a chain at 4096 clips. */
	if (!object) return 0;
	const uint8_t* buckets = (const uint8_t*)(uintptr_t)rd64(object + 0x48);
	uint32_t count = rd32(object + 0x50);
	if (!ok(buckets) || count >= 0x10001) return 0;
	int n = 0;
	for (uint32_t b = 0; b < count; ++b) {
		const uint8_t* node = (const uint8_t*)(uintptr_t)rd64(buckets + (uint64_t)b * 8);
		while (ok(node) && n < 0x1000) {
			if (n < max) out[n] = rd32(node);
			node = (const uint8_t*)(uintptr_t)rd64(node + 0x10);
			++n;
		}
	}
	return n;
}

int anim_clips_has(const uint8_t* object, uint32_t clip)
{
	/* 0x75470: `mov edx,0x200 ; call 72bee ; cmp eax,r15d ; cmovl r15d,eax` then a linear search. */
	static uint32_t clips[0x200];
	int n = anim_clips_list(object, clips, 0x200);
	if (n > 0x200) n = 0x200;
	for (int i = 0; i < n; ++i)
		if (clips[i] == clip) return 1;
	return 0;
}

int anim_clips_resolve(const AnimClipStore* store, uint32_t dict, uint32_t* clip)
{
	/* 0x72ea3..0x72f6c. Without a dictionary object v0.6 accepts a caller-chosen clip unchecked
	 * (`test ebx,ebx ; jne 72f6c`) and refuses the default one. */
	const uint8_t* object = anim_clips_dict(store, dict);
	if (!object) return *clip != 0;
	if (!*clip) {
		uint32_t first = 0;
		int n = anim_clips_list(object, &first, 1);
		*clip = anim_clips_has(object, CLIP_BASE) ? CLIP_BASE : (n > 0 ? first : 0);
	}
	return anim_clips_has(object, *clip);
}
