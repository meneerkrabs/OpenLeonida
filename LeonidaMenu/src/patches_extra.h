#ifndef LEONIDA_PATCHES_EXTRA_H
#define LEONIDA_PATCHES_EXTRA_H
#include <stdint.h>

/* VI-Patches Menu rows (v0.6 p192), faithful transcription of the v0.6-menu-ELF.
   Scan result (tools/v06_port.py 0x47703..0x47f40 and 0x4745d..0x476f2): these rows make
   ZERO game calls through the dispatcher 0x5c160. They are menu-state -> 32-bit boot mask
   (menu-ELF 0x47848 / 0x47703..0x47871) plus loader-side stores. Everything that needs the
   loader stays inert here (named blockers in patches_extra.c). */

/* Row indexes of kPatches. */
enum { PX_FPS = 0, PX_RESOLUTION, PX_PROPRESET, PX_ULTRAWIDE, PX_SKIPLOGOS, PX_WEATHER,
       PX_NOBLOOM, PX_FREECAM = 13, PX_LUCIA, PX_NOCLOTHING, PX_CLOSEFIX = 17 };

/* Mask bit (first bit) per row; choice rows add the value. -1: not a plain bit. */
int32_t patches_extra_bit(int row, int32_t value);

/* Menu-ELF 0x47e84..0x47eaf: byte the FPS row stores in the loader byte 0xebbbb08 for a
   choice (1 -> 3, 3 -> 0xff, otherwise the saved byte). */
uint8_t patches_extra_fps_byte(uint32_t choice, uint8_t saved);
/* Menu-ELF 0x47ecb: 16-byte preset row for a choice at 0x115b10 (+16 * choice). */
const uint32_t* patches_extra_fps_preset(uint32_t choice);

/* Inert gate: returns the named blocker for a row, or 0 when nothing blocks it. */
const char* patches_extra_blocker(int row);
#endif
