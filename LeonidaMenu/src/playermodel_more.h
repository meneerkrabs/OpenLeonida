#ifndef OL_PLAYERMODEL_MORE_H
#define OL_PLAYERMODEL_MORE_H
#include <stdint.h>
#include "fx.h"
#include "outfit_more.h"

/* Player Model Menu, second pass (v0.6 p19). Builds on player_model2.c: the info resolvers of outfit_more.c
 * unblock the Lucia/Jason animation target lookup, and the favorites file writer 0x5f163 is transcribed
 * with the file-operation table of the menu behind callbacks. Rows 2..5 stay inert, see pmm_row_status(). */

/* ---- Favorite current model: outfits.cfg image (0x5f163, hash 0x60c00, file ops 0x61ba1) ----
 * Layout of the image at menu 0x136d98: u32 magic 'LOF1' (+0), u16 version 3 (+4), u16 0x15 (+6), u32 count (+8)
 * at 0x136da0, u32 FNV-1a of bytes [0x10 .. 0x10 + 0x880 + 8*count) at +0xc (0x136da4); favorites u64[0xe6] at
 * +0x160 (0x136ef8). Size written = 0x890 + 8 * count; hashed length = 0x880 + 8 * count. */
#define PMM_CFG_HEADER 0x15000331464f4cull
#define PMM_CFG_HASH_FROM 0x10u
uint32_t pmm_fnv1a(const uint8_t* p, uint32_t n);          /* 0x60c00: basis 0x811c9dc5, prime 0x1000193 */
uint32_t pmm_cfg_size(uint32_t count);                     /* 0x890 + 8 * count */
/* Fill header, count and hash of an image buffer of at least pmm_cfg_size(count) bytes; returns the size. */
uint32_t pmm_cfg_finalize(uint8_t* img, uint32_t count);

/* File operation table of the menu (0x11a420, five function pointers) as used by 0x61ba1. */
typedef struct PmmFileOps {
	int (*open)(const char* path, int flags, int mode);    /* [0] */
	int64_t (*write)(int fd, const void* buf, uint64_t n); /* [1] */
	int (*close)(int fd);                                  /* [2] */
	int (*mkdir)(const char* path, int mode);              /* [3] */
	int (*rename)(const char* from, const char* to);       /* [4] */
} PmmFileOps;
#define PMM_PATH "/data/leonida/config/outfits.cfg"
#define PMM_TMP ".tmp"
/* 0x61ba1: mkdir /data/leonida (0x1ff) and /data/leonida/config (0x1ff), open path+".tmp" (0x601, 0x1b6),
 * write, close, rename. Returns 0 on success, -1 when an op is missing/open fails, -2 short write (or the
 * negative write result), else the rename result. */
int pmm_write_file(const PmmFileOps* ops, const void* img, uint32_t size);
/* Whole 0x5f163: finalize + write. Returns 0 on success, negative on error. */
int pmm_fav_save(const PmmFileOps* ops, uint8_t* img, uint32_t count);

/* ---- Lucia's / Jason's animations: target lookup (.text 0x5d8..0x65c) ---- */
/* model index (0 Lucia, 1 Jason) -> hash from the model table 0xea750 (stride 12); then 0x5ef7e/0x5efe7. */
uintptr_t pmm_anim_target_info(int index, uint64_t hash, int* ok);  /* ok = info class equals the index */
#define PMM_HASH_LUCIA 0x6b13b6b43f959856ull
#define PMM_HASH_JASON 0xfbf1dae41545b75dull
/* .text 0x6eb..0x762: the ped record (native 0x707c390, 0 slots) holds two handles; handle 0 is tried first
 * (cmoveq r12 -> 0x128930), the one whose info +0x58 u32 matches want. Returns the info or 0. */
uintptr_t pmm_anim_find_info(const uint64_t handles[2][2], uint32_t want);

const char* pmm_row_status(int row); /* Player Model Menu rows 0..6 in v0.6 order; "" when not inert */
#endif
