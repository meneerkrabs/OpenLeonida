/* Session options (v0.6 p67) and Overlay Menu (v0.6) - faithful transcription, see session_overlay.h.
 *
 * EVIDENCE. Read from the v0.6 menu-ELF (leonida06-menu.elf, vaddr = Ghidra address - 0x100000):
 *   - the row records (word pointer after the label pointer) at .data.rel.ro 0xd03a0.. (Overlay Menu: FPS
 *     0x184fa0, Frame time 0x184fa4, CPU temperature 0x184fa8, GPU temperature 0x184fac, Fan speed
 *     0x184fb0) and parity/v06/viceonline-protocol.md section 7 (Session options words);
 *   - the Session options consumers inside the big functions 0x13b821 (.text 0x3b821, session screen), 0x175d31
 *     (.text 0x75d31, per-frame session tick) and 0x17ee34 (.text 0x7ee34, shared world, ends 0x843e6).
 * The native dispatchers (menu 0x5b9cf and 0x5c160) add 0x400000 themselves, so every handler below is the
 * v0.6 immediate + 0x400000, the convention of tools/game/native_handlers.tsv. tools/v06_port.py --verify
 * checks every #define that carries a "v0.6 0x<site>" comment against the ELF with that bias.
 *
 * Blockers (named; every row stays inert, nothing is invented):
 *   B-ROLE     Host the world: the v0.6 role word 0x162834 is written from the link state 0x162a80 and the two
 *              session ids (so_role, transcribed). What is missing is the session link itself (the port's
 *              viceonline_menu.c has its own state machine and no ghost) and the authority over time, weather and
 *              population in 0x17ee34, which hangs on the channel-0x45 bulk transport.
 *   B-CH45     Sync area, Shared world up to (m), Sync engine: channel 0x45 encode/decode and the mirrored ped and
 *              vehicle lifecycle (0x17ee34) need the bulk channel and the ghost peds; the port has neither.
 *              so_out_of_range is the radius decision of v0.6 and is pinned, but nothing retires entities.
 *   B-GHOST    Friendly fire: word 0x16282c is only copied to 0x162830 at .text 0x3da85; the damage consumers
 *              (.text 0x7a9f4, 0x8a64a, 0x8d896, 0x8d8c7) need the ghost identity and a verified damage-event
 *              ownership gate. Neither exists in the port.
 *   B-TAGDRAW  Show name tag: the LOS probe 0x6b6c170 is a primitive here (so_name_tag_los). The world-to-screen
 *              projection (menu FUN_0015b36e = .text 0x5b36e) and the tag table draw are not ported.
 *   B-STATUSUI Status bar: the colour decision is pinned, the HTML-like text buffers 0x163dd0/0x163428 and the
 *              menu UI layer that draws them are not ported.
 *   B-DEBUGUI  Debug overlay: gate and "ghost error" unit pinned; the packet-age / RTT line is drawn by the menu UI
 *              layer from buffers at 0x168530, not ported.
 *   B-RENDER   FPS, Frame time: v0.6 divides the menu frame counter 0x11a348 by a microsecond clock, which is the
 *              menu tick. The port needs an independent render counter, a monotonic clock and an always-on text
 *              sink; none of the three is wired here. so_fps_step is the exact v0.6 arithmetic.
 *   B-SENSOR   CPU temperature, GPU temperature, Fan speed: v0.6 only reads the three toggle words 0x184fa8/ac/b0
 *              (into the active-line counter at .text 0x50788..0x507ce). No sensor read was found in the
 *              scanned ranges; a sensor source with units, freshness and an unavailable state does not exist.
 */
#include "session_overlay.h"

/* ---- natives (runtime = v0.6 immediate + 0x400000) ---- */
#define H_NAME_TAG_LOS 0x6f6c170u  /* v0.6 0x7d4ce: movl $0x6b6c170,%edi; 6 slots {src(2), dst(2), 1, 0} */
#define H_POPCTL_TRAINS 0x71950d0u /* v0.6 0x7eee1: 1 slot {0}; log "popctl: random trains back on" */
#define H_POPCTL_A 0x7065da0u      /* v0.6 0x7f1bd: 1 slot {0}, reached with role word 0x178d80 == 2 */
#define H_POPCTL_B 0x706a230u      /* v0.6 0x7f1d0: 1 slot {0} */
#define H_POPCTL_C 0x706abe0u      /* v0.6 0x7f1e3: 1 slot {0} */
#define H_POPCTL_D 0x71c3b10u      /* v0.6 0x7f1f6: 1 slot {0} */

/* Population-control call group of 0x17ee34; the role of each native is not named in the tsv, so they are
 * listed (address, slots, site) and never called by the port. */
const uint32_t g_soPopctl[5][3] = {
	{H_POPCTL_TRAINS, 1, 0x7eee1}, {H_POPCTL_A, 1, 0x7f1bd}, {H_POPCTL_B, 1, 0x7f1d0},
	{H_POPCTL_C, 1, 0x7f1e3},      {H_POPCTL_D, 1, 0x7f1f6},
};

/* ---- constants (menu .rodata, read from the ELF) ---- */
#define SO_RADIUS_FLOOR 80.0f      /* .rodata 0xd39dc, .text 0x827cd / 0x82b28: used below 0x50 m */
#define SO_RADIUS_HYST (-40.0f)    /* .rodata 0xd3780, .text 0x82b5b: added while the out flag is set */
#define SO_TAG_RANGE 400.0f        /* .rodata 0xd3704, .text 0x7d436 */
#define SO_TAG_LOS_FRAMES 8u       /* .text 0x7d479 cmpl $8 */
#define SO_GHOST_UNIT 1000.0f      /* .rodata 0xd3640, .text 0x7d67f */
#define SO_FPS_WINDOW_MAX_US 0x2dc6c1 /* .text 0x50c64: a longer gap restarts the window */
#define SO_FPS_WINDOW_MIN_US 0x7a120  /* .text 0x50eef: 500 ms */
#define SO_FPS_NONE 0xffffu        /* .data 0x11a2cc initial (bytes ffff0000) */

const SoRow g_soRows[SO_ROWS] = {
	{"Session options", "Host the world",                   0x119474, 1, 0, 0, 0,       0x3da93, "B-ROLE: session link and time/weather/population authority (0x17ee34)"},
	{"Session options", "Sync area (peds + traffic)",       0x119478, 1, 0, 0, 0,       0x7eef9, "B-CH45: bulk channel 0x45 and mirrored ped/vehicle lifecycle"},
	{"Session options", "Shared world up to (m)",           0x119fa8, 500, 100, 1000, 50, 0x827be, "B-CH45: out-of-range retirement of mirrored entities"},
	{"Session options", "Friendly fire",                    0x16282c, 0, 0, 0, 0,       0x3da85, "B-GHOST: ghost identity and verified damage-event ownership gate"},
	{"Session options", "Show name tag",                    0x119780, 1, 0, 0, 0,       0x7d41a, "B-TAGDRAW: world-to-screen head projection and tag draw"},
	{"Session options", "Status bar (top of the screen)",   0x119640, 1, 0, 0, 0,       0x3d790, "B-STATUSUI: renderer and visibility lifecycle of the status bar"},
	{"Session options", "Debug overlay",                    0x16d6d4, 0, 0, 0, 0,       0x7d61d, "B-DEBUGUI: draw path for packet age / ghost error / RTT"},
	{"Session options", "Sync engine (set by the session)", 0x162c90, 0, 0, 0, 0,       0x3c464, "B-CH45: negotiated channel-0x45 engine state, owned by the session"},
	{"Overlay Menu", "FPS",                                 0x184fa0, 0, 0, 0, 0,       0x50788, "B-RENDER: independent render counter, monotonic clock, text sink"},
	{"Overlay Menu", "Frame time (ms)",                     0x184fa4, 0, 0, 0, 0,       0x51e3c, "B-RENDER: same render interval and sink; v0.6 draws it only inside the FPS line"},
	{"Overlay Menu", "CPU temperature",                     0x184fa8, 0, 0, 0, 0,       0x50797, "B-SENSOR: no CPU sensor source"},
	{"Overlay Menu", "GPU temperature",                     0x184fac, 0, 0, 0, 0,       0x507a4, "B-SENSOR: no GPU sensor source"},
	{"Overlay Menu", "Fan speed",                           0x184fb0, 0, 0, 0, 0,       0x507b1, "B-SENSOR: no fan metric source"},
};

int so_row_live(int row) { (void)row; return 0; }

int so_role(int host_toggle, uint32_t link_state, uint16_t id_a, uint16_t id_b)
{
	int role = host_toggle != 0;
	if ((link_state & ~1u) == 6u && id_a != 0 && id_b != 0)
		role = (id_a != id_b) + 1;
	return role;
}

float so_radius_limit(int32_t radius, int was_out)
{
	float lim = radius >= 0x50 ? (float)radius : SO_RADIUS_FLOOR;
	if (was_out) lim += SO_RADIUS_HYST;
	return lim;
}

int so_out_of_range(float dist2d, int32_t radius, int was_out)
{
	return dist2d > so_radius_limit(radius, was_out);
}

int so_name_tag_gate(int toggle, float dist, uint32_t state)
{
	return toggle != 0 && dist < SO_TAG_RANGE && state < 2u;
}

int so_name_tag_los_due(uint32_t frame, uint32_t last_frame)
{
	return (uint32_t)(frame - last_frame) >= SO_TAG_LOS_FRAMES;
}

int so_name_tag_los(FxEntity src, FxEntity dst)
{
	uint64_t a[6] = {src.slot[0], src.slot[1], dst.slot[0], dst.slot[1], 1, 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_NAME_TAG_LOS, a, 6, out);
	return (int)(out[0] & 1u);
}

int so_status_bar_gate(int toggle, int link) { return toggle != 0 && link != 0; }

const char* so_ping_colour(uint32_t ping_ms)
{
	if (ping_ms < 0x50u) return "#5CFF8A";
	if (ping_ms < 0x96u) return "#FFC857";
	return "#FF6B6B";
}

int so_ghost_error_mm(float metres)
{
	if (metres < 0.0f) return -1;   /* v0.6 prints "?" */
	return (int)(metres * SO_GHOST_UNIT);
}

void so_fps_init(SoFps* s)
{
	s->last_us = 0;
	s->last_frame = 0;
	s->fps = SO_FPS_NONE;
	s->tenths = 0;
}

int so_fps_step(SoFps* s, int64_t now_us, uint32_t frame)
{
	int64_t d = now_us - s->last_us;
	if (s->last_us == 0 || d < 0 || d >= SO_FPS_WINDOW_MAX_US) {   /* .text 0x50c76: restart the window */
		s->last_us = now_us;
		s->last_frame = frame;
		return 0;
	}
	if (d < SO_FPS_WINDOW_MIN_US || frame == s->last_frame) return 0;
	uint64_t delta = (uint32_t)(frame - s->last_frame), iv = (uint64_t)d;
	s->fps = (uint32_t)((iv / 2 + delta * 1000000u) / iv);
	s->tenths = (uint32_t)((delta * 50u + iv) / (delta * 100u));
	s->last_us = now_us;
	s->last_frame = frame;
	return 1;
}

uint32_t so_fps_colour(uint32_t fps)
{
	uint32_t c = 0x5ce07a;
	if (fps < 0x1c) c = 0xffc83c;
	if ((int32_t)fps < 0x14) c = 0xff4b4b;
	return c;
}
