#ifndef OL_SESSION_OVERLAY_H
#define OL_SESSION_OVERLAY_H

#include <stdint.h>
#include "fx.h"

/* Session options (v0.6 page 67, 8 rows) and Overlay Menu (5 rows): faithful transcription of the v0.6
 * menu-ELF. See session_overlay.c for the evidence per row and the named blockers. Every row is inert
 * in the port (so_row_live() == 0): what is here are the v0.6 words, ranges, decision functions,
 * thresholds and the one game call (the name-tag line-of-sight probe), pinned by
 * tests/test_session_overlay.py. Nothing here writes to the game or to the menu state. */

#define SO_ROWS 13

typedef struct SoRow {
	const char* page;
	const char* row;
	uint32_t word;       /* v0.6 menu-ELF address of the row's value word (data/bss vaddr) */
	int32_t init, min, max, step;   /* min == max == 0: plain toggle */
	uint32_t site;       /* v0.6 .text address of the code that reads the word for this row */
	const char* blocker; /* named blocker; never 0: every row is inert */
} SoRow;

extern const SoRow g_soRows[SO_ROWS];
int so_row_live(int row);   /* 0 for every row (inert) */

/* ---- Session options: pure v0.6 decisions ---- */

/* Role word 0x162834 (.text 0x3da93..0x3dacd): "Host the world" toggle, link state word 0x162a80, the two
 * u16 session ids 0x162894 / 0x162896. 0 = none, 1 = host, 2 = guest. */
int so_role(int host_toggle, uint32_t link_state, uint16_t id_a, uint16_t id_b);

/* Shared-world limit (.text 0x827be..0x82b78), horizontal (x, y) distance in metres: the radius row,
 * floored at 80 m, minus 40 m of hysteresis once the entity was already out. Returns the new
 * "out of range" flag (word 0x178d84). */
float so_radius_limit(int32_t radius, int was_out);
int so_out_of_range(float dist2d, int32_t radius, int was_out);

/* Name tag (.text 0x7d41a..0x7d452): toggle word 0x119780, distance below 400 m, state < 2. */
int so_name_tag_gate(int toggle, float dist, uint32_t state);
/* Name-tag line of sight (.text 0x7d4ce): native 0x6b6c170, 6 slots {src(2), dst(2), 1, 0}, run at most
 * every 8 frames (word 0x162c80). Returns bit 0 of the result; the tag draw itself is not ported. */
int so_name_tag_los_due(uint32_t frame, uint32_t last_frame);
int so_name_tag_los(FxEntity src, FxEntity dst);

/* Status bar (.text 0x3d790..0x3d7a9 and the ping colour at 0x3d9ce..0x3d9e2). */
int so_status_bar_gate(int toggle, int link);
const char* so_ping_colour(uint32_t ping_ms);

/* Debug overlay (.text 0x7d61d, 0x7d65c..0x7d68e): the ghost error in millimetres, or -1 for the "?" text. */
int so_ghost_error_mm(float metres);

/* ---- Overlay Menu: FPS and frame time (.text 0x50eef..0x50f5e, 0x51e1c..0x51e7d) ---- */
typedef struct SoFps {
	int64_t last_us;      /* 0x18e308 */
	uint32_t last_frame;  /* 0x18e2f0 */
	uint32_t fps;         /* 0x11a2cc, 0xffff until the first sample */
	uint32_t tenths;      /* 0x18e2f4, frame time in tenths of a millisecond */
} SoFps;
void so_fps_init(SoFps* s);
/* One sample step; returns 1 when a new sample was taken. now_us / frame are the clock and frame counter
 * the caller owns (see the render-counter blocker in session_overlay.c). */
int so_fps_step(SoFps* s, int64_t now_us, uint32_t frame);
uint32_t so_fps_colour(uint32_t fps);   /* 0xRRGGBB */

#ifdef SESSION_OVERLAY_TEST
extern const uint32_t g_soPopctl[5][3]; /* {game address, slots, v0.6 site} */
#endif

#endif
