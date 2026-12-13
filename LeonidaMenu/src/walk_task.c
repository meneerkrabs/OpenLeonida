#include "walk_task.h"
#include "fx.h"

/* Eboot runtime 0x71308a0, file 0x6d348a0; native_handlers.tsv:4549.
 * v0.6 menu ELF vaddr 0x8edce..0x8ee42 (file +0x1000), call 0x8ee35;
 * independent builder at 0x9556c, call 0x955cd. Run only on the game's
 * script tick, after reproduction of the task prerequisites in TESTPLAN.md. */
#define NATIVE_WALK_STRAIGHT ((uintptr_t)0x71308a0u)

static int finite_coord(float v)
{
    return v >= -__FLT_MAX__ && v <= __FLT_MAX__;
}

int walk_to(float x, float y, float z, float speed)
{
    FxEntity ped;
    /* Local policy: finite XYZ and positive blend <= 3.0. Not a game world-bounds check.
     * E 0x7130bc0..0x7130bf4 clamps the blend; menu calls use e.g. 1.0, 2.0, 3.0. */
    if (!finite_coord(x) || !finite_coord(y) || !finite_coord(z) || !(speed > 0.0f && speed <= 3.0f)) return 0;
    if (!fx_player(&ped) || !ped.slot[0]) return 0;
    const uint64_t a[12] = {
        ped.slot[0],                                      /* 0 +00: M 8edef/8edf7; E 7130941, 345854e. */
        ped.slot[1],                                      /* 1 +08: M 8edef/8edf7; E 7130944. */
        fx_xy(x, y),                                      /* 2 +10: M 8ee04; E 713093c. */
        fx_float(z),                                      /* 3 +18: M 8ee09/8ee0e, W=0; E 713093c. */
        fx_float(speed) | (UINT64_C(0xffffffff) << 32),   /* 4 +20,+24: M 8ee12/8ee17; E 7130976/71308de. */
        fx_float(0.25f) << 32,                            /* 5 +28,+2c: M 8edea/8ee1b; E 7130950/7130983. */
        fx_float(40000.0f),                               /* 6 +30,+34: M 7ea2c loads d3990, 8ee22 stores; +34 zero from 8edea. E 7130990/71308f6. */
        0,                                                /* 7 +38: M 8edea, E 71308f6 (+34..43 optional entity). */
        0,                                                /* 8 +40: M 8ede5, E 71308f6 through +43; +44..47 not read. */
        0,                                                /* 9 +48: M 8ede5; E does not read +48..4f. */
        0,                                                /* 10 +50: M 8ede5; E 713099d/7130b85 (zero sentinel). */
        0,                                                /* 11 +58: M 8ede5; E 713099d/7130b94 (XYZ mask ignores W). */
    };
    fx_native(NATIVE_WALK_STRAIGHT, a, 12, 0);
    return 1; /* Direct call returned; no enqueue or movement acknowledgement. */
}
