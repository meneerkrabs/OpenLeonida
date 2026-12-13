#ifndef LEONIDA_PATCHES_RESOLUTION_H
#define LEONIDA_PATCHES_RESOLUTION_H

#include <stdint.h>

/* v0.6 loader VP_r1080/VP_r720 (notes/v06-loader-vipatch-sites.txt:126-133).
 * All 21 stock bytes independently matched PPSA38500 01.002.001. Runtime
 * 0x66eadc0; loader base 0x400000 plus eboot RVA 0x62eadc0. No tick writer:
 * these instructions cross store boundaries and must not run mid-write. */
#define PATCHES_RESOLUTION_SITE UINT64_C(0x66eadc0)
#define PATCHES_RESOLUTION_SIZE 21u
static const uint8_t patches_resolution_bytes[3][PATCHES_RESOLUTION_SIZE] = {
    {0xc4,0xe2,0x79,0x18,0x05,0x23,0x0c,0x99,0x03,0xc5,0xf8,0x13,0x87,0x90,0x00,0x00,0x00,0xc3,0xcc,0xcc,0xcc},
    {0xc7,0x87,0x90,0x00,0x00,0x00,0x00,0x00,0x00,0x3f,0xc7,0x87,0x94,0x00,0x00,0x00,0x00,0x00,0x00,0x3f,0xc3},
    {0xc7,0x87,0x90,0x00,0x00,0x00,0xab,0xaa,0xaa,0x3e,0xc7,0x87,0x94,0x00,0x00,0x00,0xab,0xaa,0xaa,0x3e,0xc3},
};

static inline int patches_resolution_equal(const uint8_t* a, const uint8_t* b)
{
    for (unsigned i = 0; i < PATCHES_RESOLUTION_SIZE; ++i)
        if (a[i] != b[i]) return 0;
    return 1;
}

/* Loader only. Caller must hold a pre-render startup barrier, confirmed by its
 * platform integration, until after this call and instruction synchronization.
 * Callbacks return 1 for an exact successful transfer, 0 otherwise.
 * Returns 1 for requested bytes confirmed, 0 for no change/refusal or verified
 * rollback, -1 if rollback cannot be verified (do not resume the process). */
static inline int patches_resolution_boot(uint32_t mask, int startup_quiescent,
                                         int (*read_exact)(uint64_t, uint8_t*, unsigned),
                                         int (*write_exact)(uint64_t, const uint8_t*, unsigned))
{
    const unsigned mode = (mask >> 14) & 3u;
    const uint64_t site = PATCHES_RESOLUTION_SITE;
    const unsigned n = PATCHES_RESOLUTION_SIZE;
    uint8_t saved[PATCHES_RESOLUTION_SIZE], actual[PATCHES_RESOLUTION_SIZE];
    if (!startup_quiescent || mode > 2 || !read_exact || !write_exact || !read_exact(site, saved, n)) return 0;
    const uint8_t* want = patches_resolution_bytes[mode];
    if (patches_resolution_equal(saved, want)) return 1;
    if (!patches_resolution_equal(saved, patches_resolution_bytes[0]) &&
        !patches_resolution_equal(saved, patches_resolution_bytes[1]) &&
        !patches_resolution_equal(saved, patches_resolution_bytes[2])) return 0;
    if (write_exact(site, want, n) && read_exact(site, actual, n) && patches_resolution_equal(actual, want)) return 1;
    (void)write_exact(site, saved, n);
    if (read_exact(site, actual, n) && patches_resolution_equal(actual, saved)) return 0;
    return -1;
}

#endif
