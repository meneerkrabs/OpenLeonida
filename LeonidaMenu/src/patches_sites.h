#ifndef LEONIDA_PATCHES_SITES_H
#define LEONIDA_PATCHES_SITES_H

#include <stdint.h>

/*
 * eboot code sites behind three VI-Patches rows (v0.6 p192) that the v0.6 loader applies
 * live through its cf_set()/code_patch() pair: LeonidaLoader_v0.6.elf carries them as the
 * VP_noblur / VP_uncensored / VP_fps40 site tables (.data.rel.ro 0x4617e0 / 0x461840 / 0x461ba0,
 * each site {u64 runtime address, i64 length, u8* expect, u8* patch}).  The expect bytes below
 * were read back from eboot 01.002.001 at every address before this file was written.
 *
 * The four post-effect patches (vignette, dark edges, depth of field, lens flare) are NOT
 * here: they live in visual_sites.h and the rows of this module share their globals.
 *
 * `offset` is the eboot image offset (runtime address - 0x400000, the VI-Patch "RVA"); the
 * runtime address is g_args->game_base + offset, as in visual_sites.h.  The loader has to make
 * the 16 KiB page of every site writable before the menu writes a byte (see INTEGRATION.md);
 * until it reports that through ControlBlock +0x110 (LEONIDA_PATCHES_MAGIC) no writes run.
 */

enum {
	PATCH_NO_MOTION_BLUR,
	PATCH_UNCENSORED,
	PATCH_FPS_40,
	PATCH_KIND_COUNT
};

/* How a site is rewritten while the game keeps running.  Every intermediate state decodes to
   coherent code (patches_effects.c has the exact store order per plan). */
enum {
	SITE_PLAN_CALL8,  /* 5-byte `call rel32` inside one aligned 8-byte word: one store swaps the
	                   whole call (VI-Patch bytes: vxorps xmm0,xmm0,xmm0 + nop) */
	SITE_PLAN_CALDISP,/* 5-byte `call rel32` whose opcode byte is the last byte of a word: only the
	                   4-byte displacement is touched, with one aligned dword store; the call then
	                   targets a `vxorps xmm0,xmm0,xmm0 ; ret` gadget in the eboot */
	SITE_PLAN_PAIR_LO,/* two aligned dwords: the low one first (`mov ecx,edi; or ecx,0x1000` ->
	                   `movzx ecx,dil; or ecx,0x1000` -> final) */
	SITE_PLAN_BYTE    /* one byte */
};

typedef struct PatchSite {
	uint32_t offset;    /* eboot vaddr of the first byte of the whole instruction span */
	uint32_t site;      /* eboot vaddr of the first patched byte */
	uint8_t size;       /* bytes compared and swapped */
	uint8_t patch;      /* PATCH_* */
	uint8_t plan;       /* SITE_PLAN_* */
} PatchSite;

#define PATCH_SITE_COUNT 5
#define PATCHES_PAGE_SIZE 0x4000u /* same 16 KiB granularity as visual_sites.h */

/* Addresses in the loader table are runtime addresses. Subtract the image base exactly once. */
#define PATCHES_RVA(addr) ((uint32_t)(addr) - UINT32_C(0x400000))
static const PatchSite patches_sites[PATCH_SITE_COUNT] = {
	/* 0x3cec232: `call 0x3ced9f0` followed by `vmovss [rip+..],xmm0`: the blur strength store. */
	{PATCHES_RVA(0x03cec232), PATCHES_RVA(0x03cec232), 5, PATCH_NO_MOTION_BLUR, SITE_PLAN_CALL8},
	/* 0x3cec0ef: the same call shape inside the other blur setter; the opcode is the last byte
	   of the word 0x3cec0e8, so only its displacement can be swapped atomically. */
	{PATCHES_RVA(0x03cec0ef), PATCHES_RVA(0x03cec0f0), 4, PATCH_NO_MOTION_BLUR, SITE_PLAN_CALDISP},
	/* 0x887b8a4: `mov ecx,edi ; or ecx,0x1000` (two dwords, both 4-byte aligned; the second one
	   is the first dword of the next block, 0x887b8a8, and is part of this site implicitly). */
	{PATCHES_RVA(0x0887b8a4), PATCHES_RVA(0x0887b8a4), 4, PATCH_UNCENSORED, SITE_PLAN_PAIR_LO},
	/* 0x4373e5d / 0x44d2bce: imm8 0xff of `mov byte [rip+..],0xff` -> 0x03 (VP_fps40). */
	{PATCHES_RVA(0x04373e5d), PATCHES_RVA(0x04373e5d), 1, PATCH_FPS_40, SITE_PLAN_BYTE},
	{PATCHES_RVA(0x044d2bce), PATCHES_RVA(0x044d2bce), 1, PATCH_FPS_40, SITE_PLAN_BYTE},
};

/* ControlBlock +0x110 (first word of reserved_110): LEONIDA_PATCHES_MAGIC once the loader made
   every patches_sites[] page writable.  Zero in a loader that did not: nothing is written then. */
#define LEONIDA_PATCHES_MAGIC UINT32_C(0x50544331) /* "PTC1" */
#define OL_PATCHES_MAGIC_OFFSET 0x110u

/* 0x110 unlocks the existing text sites. A separate loader capability at 0x114
   grants the v0.6 FPS data writes; an old loader never grants it. */
#define OL_PATCHES_FPS_MAGIC_OFFSET 0x114u
#define LEONIDA_PATCHES_FPS_MAGIC UINT32_C(0x46505331)

#endif
