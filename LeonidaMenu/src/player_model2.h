#ifndef OL_PLAYER_MODEL2_H
#define OL_PLAYER_MODEL2_H

#include <stdint.h>
#include "fx.h"

/* Player Model Menu (v0.6 p19), game side, transcribed from leonida06-menu.elf. See player_model2.c
 * for the address list, slot counts and the blockages. Pure helpers take the v0.6 menu words as
 * parameters; nothing here touches the menu tables. */

/* Named blockages: a row that needs one of these stays inert. */
enum {
	PM2_BLOCK_NONE = 0,
	PM2_BLOCK_FAV_WRITER,    /* 0x5f163 outfits.cfg writer (file helpers 0x60c00/0x60907/0x60933/0x61ba1) */
	PM2_BLOCK_WARDROBE,      /* 0x5f39c engine + 0x5d533 appearance copy + 0x61add mask merge */
	PM2_BLOCK_GIVE_ENGINE,   /* 0x60e3a (FUN_00160e3a): the weapon give engine behind 0x60d4f */
	PM2_BLOCK_ANIMAL_TASK,   /* 0x30838..0x30e41 target search and task argument packing */
	PM2_BLOCK_INFO_RESOLVER  /* 0x5ef7e/0x5efe7 model-info resolver (pools 0xe961804, 0xeb58078) */
};

/* ---- Row 1: Favorite current model (0x5f0da) ---- */
#define PM2_FAV_CAP 0xe6
extern uint64_t g_pm2Fav[PM2_FAV_CAP];  /* v0.6 0x136ef8: 0xe6 u64 model hashes, last entry 0x137620 */
extern uint32_t g_pm2FavDirty;              /* v0.6 0x11a3c4: bumped on every change */
int pm2_fav_find(uint64_t hash);            /* 0x61b46: index or -1 */
int pm2_fav_first_free(void);               /* 0x61b7a: first empty index, 0xe6 when full */
/* 0x5f0da: hash = model table 0xea750[idx*12]. 1 = changed, 0 = list full. */
int pm2_fav_toggle(uint64_t hash);
int pm2_fav_save(void);                     /* 0x5f163: PM2_BLOCK_FAV_WRITER, writes nothing */

/* ---- Rows 2 and 3: Lock outfit, Keep look (0x61306, 0x5f39c) ---- */
/* Argument packers for the snapshot request, 1:1 with 0x619be. */
uint32_t pm2_snapshot_id(const uint64_t out[4]);     /* low u16 of the open result, 0xffff = none */
uintptr_t pm2_snapshot_pool(uint32_t id);            /* 0xb506570 + (id << 7) */
int pm2_snapshot_count_ok(uint32_t count);           /* 1..0xff, the 0x61a78 range check */
int pm2_wardrobe_run(int lock, int keep_look);       /* returns PM2_BLOCK_WARDROBE, writes nothing */

/* ---- Row 4: Keep weapons on model change (0x60d4f) ---- */
uintptr_t pm2_script_ctx(void);                      /* 0x60d60..0x60db4: context for id 0x8171d92, 0 = none */
int pm2_give_run(int weapon_table_index, int a, int b); /* returns PM2_BLOCK_GIVE_ENGINE after the lookup */

/* ---- Row 5: Animal attack (R2) (0x2d2f5) ---- */
int pm2_ptr_ok(uint64_t p);                          /* the canonical pointer test (0x2d2b5) */
int pm2_is_animal(const FxEntity* ped);              /* ped info +0x264 != 0xf6a70676 */
int pm2_animal_enabled(const FxEntity* ped, int toggle);       /* the flag at rbp-0xa0 */
typedef struct Pm2R2 { uint32_t raw_prev, gated_prev; } Pm2R2; /* v0.6 0x151808, 0x151804 */
/* One step of the R2 edge detector (0x2d322..0x2d379). latch = word 0x11a5a8 (cleared when set).
 * Returns the gated press mask (rbp-0x160); *raw_edge gets ebx. */
uint32_t pm2_r2_step(Pm2R2* s, uint32_t pad_bits, int ui_flags, int* latch, uint32_t* raw_edge);
int pm2_pool_ok(void);                               /* 0x61d96 */
int pm2_animal_attack_run(const FxEntity* ped, int toggle, uint32_t pad_bits, int ui_flags,
                          Pm2R2* s, int* latch);     /* PM2_BLOCK_ANIMAL_TASK when ready, else 0 */

/* ---- Rows 6 and 7: Use Lucia's / Jason's animations (.text 0x475..0x805) ---- */
#define PM2_ANIM_FIELDS 8
typedef struct Pm2AnimSwap {
	uintptr_t ped;                       /* v0.6 0x1363e8: ped info the swap went into, 0 = none */
	uint32_t old_val[PM2_ANIM_FIELDS];   /* 0x136408 + 4*i */
	uint32_t new_val[PM2_ANIM_FIELDS];   /* 0x136428 + 4*i */
} Pm2AnimSwap;
extern const uint16_t kPm2AnimOffsets[PM2_ANIM_FIELDS];     /* rodata 0xd4460 */
void pm2_anim_exclusive(int* lucia, int* jason, int prev_choice); /* 0x475..0x49a */
int pm2_anim_choice(int lucia, int jason);                  /* 0x4a1..0x4c0: 0 off, 1 Lucia, 2 Jason */
int pm2_anim_target(int choice, int ped_ok, int lucia_plays, int jason_plays, int gate_a, int gate_b);
void pm2_anim_apply(Pm2AnimSwap* s, uintptr_t ped, uintptr_t target_info);   /* 0x78f..0x7d6 */
int pm2_anim_restore(Pm2AnimSwap* s);                       /* 0x571..0x5a3: fields restored */

#endif
