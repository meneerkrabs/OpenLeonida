/* The 11 blocked VI-Patches rows (v0.6 p192), transcribed from the v0.6 menu ELF and loader.
   No fx_* primitive is used: v0.6 makes no dispatcher call for these rows (they are menu state
   -> boot mask, see patches_extra.h); the effect lives in the v0.6 loader (cf_set/code_patch,
   site tables CF/VP_* in .data.rel.ro 0x461200..0x462640). All rows stay inert here. */
#include "patches_extra.h"
#include "patches_extra2.h"

/* Row state slots, read from the v0.6 row records 0xcd080 + 0x40*row (+16). */
#define PX2_SLOT_FPS        0x14ea28u /* v0.6 0x47df6 */
#define PX2_SLOT_RESOLUTION 0x11a3b0u /* v0.6 0x4784d triple[0] */
#define PX2_SLOT_PROPRESET  0x11a3b4u /* v0.6 0x4784d triple[1] */
#define PX2_SLOT_ULTRAWIDE  0x11a3b8u /* v0.6 0x4784d triple[2] */
#define PX2_SLOT_SKIPLOGOS  0x11a3bcu /* v0.6 0x477eb */
#define PX2_SLOT_WEATHER    0x184f84u /* v0.6 0x477ae */
#define PX2_SLOT_NOBLOOM    0x184f88u /* v0.6 0x4773c */
#define PX2_SLOT_FREECAM    0x184f90u /* v0.6 0x4745d */
#define PX2_SLOT_LUCIA      0x184f94u /* v0.6 0x47794 */
#define PX2_SLOT_NOCLOTHING 0x11a3c0u /* v0.6 0x477fc */
#define PX2_SLOT_CLOSEFIX   0x184f9cu /* v0.6 0x4775f */
#define PX2_ADDR_FREECAM_FLAG 0xebc7e00u /* v0.6 0x4749a loader capability bit 0 */
#define PX2_ADDR_FPS_BYTE   0xebbbb08u /* v0.6 0x47ea8 */

static const Px2Site kSites_fps40[] = {
	{0x4373e5du, 1},
	{0x44d2bceu, 1},
};
static const Px2Site kSites_res1080[] = {
	{0x66eadc0u, 21},
};
static const Px2Site kSites_res720[] = {
	{0x66eadc0u, 21},
};
static const Px2Site kSites_taa[] = {
	{0x4f3445u, 6},
	{0x4f348au, 4},
	{0x4f6e24u, 4},
	{0x4f6e73u, 4},
	{0x4f7014u, 4},
	{0x4f7053u, 6},
	{0x4fb9c9u, 4},
	{0x756283u, 6},
	{0x1471014u, 4},
	{0x18960f2u, 4},
	{0x18997a4u, 6},
	{0x2096653u, 4},
	{0x2d93532u, 4},
	{0x2efc165u, 6},
	{0x3909c44u, 4},
	{0x3c5824au, 4},
	{0x3c5829cu, 6},
	{0x3c583dcu, 4},
	{0x3ce6abau, 7},
	{0x420fb6bu, 4},
	{0x4371ee0u, 4},
	{0x45c5882u, 4},
	{0x48a46e3u, 4},
	{0x499bcaau, 7},
	{0x499d560u, 4},
	{0x66e5ef3u, 6},
	{0x66e5f8bu, 6},
	{0x66e676au, 4},
	{0x66e6c98u, 4},
	{0x67ef6b0u, 4},
	{0x682b77cu, 4},
	{0x68b09ccu, 4},
	{0x68b1040u, 4},
	{0x7356c15u, 6},
	{0x8828de8u, 4},
	{0x8828e03u, 6},
	{0x8828ec3u, 6},
	{0x8828ee2u, 4},
	{0x882a873u, 6},
	{0x882a892u, 4},
	{0x882a954u, 6},
	{0x882a973u, 4},
	{0x891ca7bu, 4},
	{0x8f6eab8u, 4},
};
static const Px2Site kSites_pssr[] = {
	{0x1471014u, 4},
	{0x2096653u, 4},
	{0x3909c44u, 4},
	{0x3ce6abau, 7},
	{0x420fb6bu, 4},
	{0x4371ee0u, 4},
	{0x45c5882u, 4},
	{0x48a46e3u, 4},
	{0x499bcaau, 7},
	{0x499d560u, 4},
	{0x67ef6b0u, 4},
	{0x7356c15u, 6},
	{0x8828de8u, 4},
	{0x8828e03u, 6},
	{0x8828ec3u, 6},
	{0x8828ee2u, 4},
	{0x882a873u, 6},
	{0x882a892u, 4},
	{0x882a954u, 6},
	{0x882a973u, 4},
	{0x891ca7bu, 4},
	{0x8f6eab8u, 4},
};
static const Px2Site kSites_uw21[] = {
	{0x936a220u, 76},
	{0x1d6c03cu, 8},
	{0xe7a30cu, 8},
};
static const Px2Site kSites_uw32[] = {
	{0x936a220u, 76},
	{0x1d6c03cu, 8},
	{0xe7a30cu, 8},
};
static const Px2Site kSites_nologo[] = {
	{0x4877f43u, 9},
	{0x4877f50u, 16},
};
static const Px2Site kSites_wx[] = {
	{0x18e7406u, 10},
	{0x18e7421u, 9},
	{0x936a400u, 506},
	{0x191bf25u, 7},
};
static const Px2Site kSites_wxclassic[] = {
	{0x191bf25u, 7},
	{0x18e7406u, 10},
	{0x18e7421u, 9},
	{0x18e742cu, 6},
	{0x18e7435u, 4},
	{0x18e7439u, 5},
	{0x18e7445u, 3},
	{0x18e744fu, 1},
	{0x18e749bu, 8},
};
static const Px2Site kSites_nobloom[] = {
	{0x936bf00u, 90},
	{0xe727e9u, 23},
	{0xe732bbu, 4},
};
static const Px2Site kSites_freecam[] = {
	{0x936b000u, 945},
	{0x880f873u, 7},
	{0xe79b4cu, 7},
};
static const Px2Site kSites_mandy[] = {
	{0x9369700u, 233},
	{0x936ac00u, 286},
	{0x9369b80u, 1127},
	{0x153c28cu, 5},
	{0x707c29cu, 4},
};
static const Px2Site kSites_vicky[] = {
	{0x9369700u, 233},
	{0x936ac00u, 286},
	{0x9369b80u, 1127},
	{0x153c28cu, 5},
	{0x707c29cu, 4},
};
static const Px2Site kSites_noclothing[] = {
	{0x9369580u, 378},
	{0x9369800u, 893},
	{0x936a000u, 501},
	{0x936a39eu, 88},
	{0x936ae00u, 109},
	{0x6038f59u, 11},
	{0x707c1fbu, 5},
};
static const Px2Site kSites_closefix[] = {
	{0x69743b2u, 1},
};

#define N(a) ((uint32_t)(sizeof(a) / sizeof((a)[0])))
#define ROW(r, l, s, sb, b, nv, ns, why) \
	{r, l, s, sb, b, nv, 1, ns, why}

/* loader_consumes = 1 for every row: tools/v06_port.py + the loader scan found no consumer of
   mask bits 4, 6, 8..12, 13..21 in LeonidaLoader/source/main.c (no VP_* tables, no vipatch.cfg,
   no cf_set); the menu only publishes g_patchesMask. */
const Px2Row kPx2Rows[PX2_ROWS] = {
	ROW(PX_FPS, "FPS", PX2_SLOT_FPS, 0, 13, 3, 1,
	    "loader must consume bit 13 + value bits 22..23, publish the FPS magic after the timing/driver check and write byte 0xebbbb08 (VP_fps40 sites 0x4373e5d, 0x44d2bce ff->03)"),
	ROW(PX_RESOLUTION, "Resolution (restart)", PX2_SLOT_RESOLUTION, 0, 14, 2, 1,
	    "loader must consume boot bits 14/15 before render code runs (VP_1080p / VP_720p 0x66eadc0)"),
	ROW(PX_PROPRESET, "PS5 Pro preset (restart)", PX2_SLOT_PROPRESET, 0, 16, 2, 2,
	    "loader must consume exclusive boot bits 16/17 and install VP_taa (44 sites) / VP_pssr (22 sites)"),
	ROW(PX_ULTRAWIDE, "Ultrawide (restart)", PX2_SLOT_ULTRAWIDE, 0, 18, 2, 2,
	    "loader must consume boot bits 18/19 and install VP_uw21/VP_uw32 (cave 0x936a220, hooks 0x1d6c03c, 0xe7a30c)"),
	ROW(PX_SKIPLOGOS, "Skip intro logos (restart)", PX2_SLOT_SKIPLOGOS, 0, 20, 1, 1,
	    "loader must consume boot bit 20 before VP_nologo (0x4877f43, 0x4877f50) executes"),
	ROW(PX_WEATHER, "Weather fix", PX2_SLOT_WEATHER, 0, 11, 2, 2,
	    "loader must run the exclusive Weather/Classic/Off transition (VP_weather 4 sites, VP_wxclassic 9 sites; bits 11/12, Off = no bit)"),
	ROW(PX_NOBLOOM, "No Bloom", PX2_SLOT_NOBLOOM, 0, 4, 1, 1,
	    "loader must consume bit 4 and install VP_nobloom (cave 0x936bf00, shared lens-flare site 0xe727e9, 0xe732bb)"),
	ROW(PX_FREECAM, "Freecam (R3 + Left)", PX2_SLOT_FREECAM, 0, 8, 1, 1,
	    "loader must consume bit 8, install VP_freecam (cave 0x936b000, hooks 0x880f873, 0xe79b4c) and set capability flag 0xebc7e00 bit 0"),
	ROW(PX_LUCIA, "Lucia replaced by", PX2_SLOT_LUCIA, 0, 9, 2, 2,
	    "loader must consume exclusive bits 9/10 and install VP_mandy/VP_vicky (caves 0x9369700, 0x936ac00, 0x9369b80; hooks 0x153c28c, 0x707c29c)"),
	ROW(PX_NOCLOTHING, "No clothing (restart, Down + R3)", PX2_SLOT_NOCLOTHING, 0, 21, 1, 1,
	    "loader must consume boot bit 21 (own boot call at loader 0x8c2e) and install VP_noclothing (7 sites); hotkey gate untested"),
	ROW(PX_CLOSEFIX, "Close game fix", PX2_SLOT_CLOSEFIX, 0, 6, 1, 1,
	    "loader must consume bit 6 and apply VP_closefix (0x69743b2 20->01) before story mode loads"),
};

const Px2Row* px2_row(int row)
{
	for (int i = 0; i < PX2_ROWS; i++) if (kPx2Rows[i].row == row) return &kPx2Rows[i];
	return 0;
}

int32_t px2_bit(int row, int32_t value) { return px2_row(row) ? patches_extra_bit(row, value) : -1; }

uint32_t px2_bits_mask(int row)
{
	uint32_t m = 0;
	const Px2Row* r = px2_row(row);
	if (!r) return 0;
	for (int32_t v = 0; v <= (int32_t)r->nvalues; v++) {
		int32_t b = patches_extra_bit(row, v);
		if (b >= 0) m |= 1u << b;
	}
	if (row == PX_FPS) m |= 3u << 22;
	return m;
}

int px2_loader_pending(int row) { const Px2Row* r = px2_row(row); return r ? r->loader_consumes : 0; }
const char* px2_blocker(int row) { const Px2Row* r = px2_row(row); return r ? r->blocker : "unknown row"; }

#define SET(a) do { *out = (a); return N(a); } while (0)
uint32_t px2_sites(int row, uint32_t set, const Px2Site** out)
{
	*out = 0;
	switch (row) {
	case PX_FPS: if (set == 0) SET(kSites_fps40); break;
	case PX_RESOLUTION: if (set == 0) SET(kSites_res1080); if (set == 1) SET(kSites_res720); break;
	case PX_PROPRESET: if (set == 0) SET(kSites_taa); if (set == 1) SET(kSites_pssr); break;
	case PX_ULTRAWIDE: if (set == 0) SET(kSites_uw21); if (set == 1) SET(kSites_uw32); break;
	case PX_SKIPLOGOS: if (set == 0) SET(kSites_nologo); break;
	case PX_WEATHER: if (set == 0) SET(kSites_wx); if (set == 1) SET(kSites_wxclassic); break;
	case PX_NOBLOOM: if (set == 0) SET(kSites_nobloom); break;
	case PX_FREECAM: if (set == 0) SET(kSites_freecam); break;
	case PX_LUCIA: if (set == 0) SET(kSites_mandy); if (set == 1) SET(kSites_vicky); break;
	case PX_NOCLOTHING: if (set == 0) SET(kSites_noclothing); break;
	case PX_CLOSEFIX: if (set == 0) SET(kSites_closefix); break;
	}
	return 0;
}
