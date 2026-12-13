/* Session options, second layer. See session_more.h. Sources (leonida06-menu.elf, .text): 0x3da85..0x3dacd role
 * and friendly-fire copy, 0x3c464 engine, 0x7ee34..0x7f9a0 the shared-world tick, 0x827be..0x82b78 radius,
 * 0x7a9f4 / 0x8a64a / 0x8d896 friendly-fire consumers.
 *
 * Blockers (named, nothing invented): the session link (S-LINK), channel 0x45 bulk transport (S-CH45) and the
 * ghost identity (S-GHOST) are not in this port, so no row goes live (so_row_live stays 0). What is here are the
 * decisions the rows feed, pinned to the ELF by tests/test_session_more.py. */
#include "session_more.h"

const SmRow g_smRows[8] = {
    {"Host the world",                   SM_W_HOST,      {0x3da93, 0x7f177, 0, 0}},
    {"Sync area (peds + traffic)",       SM_W_SYNC_AREA, {0x7eef9, 0x7ef8a, 0, 0}},
    {"Shared world up to (m)",           0x119fa8,       {0x827be, 0x82b28, 0, 0}},
    {"Friendly fire",                    SM_W_FF,        {0x3da85, 0x7a9f4, 0x8a64a, 0x8d896}},
    {"Show name tag",                    0x119780,       {0x7d41a, 0, 0, 0}},
    {"Status bar (top of the screen)",   0x119640,       {0x3d790, 0, 0, 0}},
    {"Debug overlay",                    0x16d6d4,       {0x7d61d, 0, 0, 0}},
    {"Sync engine (set by the session)", SM_W_ENGINE,    {0x3c464, 0x3d799, 0x7ef02, 0x7ef93}},
};

const SmRow* sm_row(const char* label)
{
    for (int i = 0; i < 8; ++i) {
        const char* a = g_smRows[i].row; const char* b = label;
        while (*a && *a == *b) { ++a; ++b; }
        if (!*a && !*b) return &g_smRows[i];
    }
    return 0;
}

int sm_sync_area_gate(int toggle, int engine, uint32_t w98, uint32_t w9c, uint32_t w860)
{
    return toggle != 0 && engine != 0 && w98 != 0 && w9c == 0 && (w860 & 1u);
}

uint32_t sm_sync_flags(uint32_t in_word, int role, int out, uint16_t extra)
{
    uint32_t f = (in_word != 0) + (role == 1) * 2u + (role == 2) * 4u + (out != 0) * 8u;
    return f | ((uint32_t)extra << 8);
}

float sm_pop_radius(int32_t v)
{
    if (v < SM_POP_MIN) return 30.0f;   /* 0x7f18b..0x7f19a */
    if (v > SM_POP_MAX) return 200.0f;  /* 0x7f343..0x7f354 */
    return (float)v;                    /* 0x7f453 */
}

float sm_pop_radius_scaled(int32_t v) { return sm_pop_radius(v) * SM_POP_SCALE; }

int32_t sm_radius_clamp(int32_t v)
{
    const SoRow* r = &g_soRows[2];
    if (v < r->min) return r->min;
    if (v > r->max) return r->max;
    return v;
}

uint8_t sm_ff_damage_byte(int ff, int a, int b)
{
    return (uint8_t)((a & 1) | ((b & 1) << 1) | ((ff != 0) << 2));
}

int sm_ff_gate(int ff, uint32_t w16a8a8, uint32_t flags, uint32_t w168364)
{
    return ff != 0 && w16a8a8 == 0 && (flags & 4u) && w168364 == 0;
}

int sm_ff_ignore_log(int ff, uint16_t id, uint32_t frame, uint32_t last_frame)
{
    /* 0x8d896: cl = (ff == 0); dl = (u16)(id - 0x191) < 0xfe70; either -> log (0x8d8c7);
     * otherwise log only when the frame distance to [0x16837c] is <= 1 (ja 0x8d8ef skips). */
    int d_in = (uint16_t)(id - 0x191u) < 0xfe70u;
    return ff == 0 || d_in || (uint32_t)(frame - last_frame) <= 1u;
}

int sm_engine_adopt(int engine, int have_link, int* log)
{
    *log = 0;
    if (have_link && engine == 0) { *log = 1; return 1; }
    return engine;
}
