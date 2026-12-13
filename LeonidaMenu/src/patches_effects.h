#ifndef LEONIDA_PATCHES_EFFECTS_H
#define LEONIDA_PATCHES_EFFECTS_H

#include <stdint.h>

/* Live eboot code patches behind the VI-Patches rows "No Motion Blur", "Uncensored" and
   "FPS = 40 FPS" (patches_sites.h).  The module never holds a game address itself: the menu
   registers two callbacks, a mapper from an 8-byte-aligned eboot offset to its memory and a
   readiness check (the loader's ControlBlock +0x110 magic).  Host tests register a mapper into
   a small buffer, so the store orders run on the Mac too. */
void patches_effects_init(uint8_t* (*map_block)(uint32_t block), int (*ready)(void));
/* Optional FPS capability. Exact RVAs (byte/dword aligned), not block RVAs. */
void patches_effects_init_fps(uint8_t* (*map_field)(uint32_t offset), int (*ready)(void));

/* Once per script tick: writes only when the loader marks the sites writable.
   Unknown bytes on a user-requested transition put the row back with fx_sound_fail(). */
void patches_effects_tick(void);

/* 1 when every site of the patch holds its patched bytes, 0 when all hold the original ones,
   -1 when they hold anything else. */
int patches_effects_state(int patch);

#endif
