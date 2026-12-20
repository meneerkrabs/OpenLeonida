#include <stdio.h>
#include <string.h>
#include "natives.h"

int32_t g_open;
static uint32_t now = 100;
static int sends, count, bad_clock;
static uint64_t args[8];
static uintptr_t address;

uint32_t fx_read32(uintptr_t addr)
{
    if (addr != 0xeb99610) bad_clock = 1;
    return now;
}

static NativeResult stub_result(uintptr_t handler, const uint64_t *slots, int n)
{
    ++sends;
    address = handler;
    count = n;
    if (n == 8) memcpy(args, slots, sizeof args);
    return (NativeResult){{11, 12, 13, 14}};
}

/* nat_result is static inline. Intercept only the call in the real glue. */
#define nat_result stub_result
#include "../LeonidaMenu/src/vise/vise_glue.c"
#undef nat_result

#define CHECK(expr) do { if (!(expr)) { puts("FAIL " #expr); return 1; } \
    ++checks; puts("PASS " #expr); } while (0)

int main(void)
{
    unsigned checks = 0;
    const deck_motion_params_t p = {1, -2, 1, 0, 1, 0.02};
    CHECK(!ol_vise_start_motion(&p));
    CHECK(capability(NULL, "natives", 7) && capability(NULL, "script_tick", 11));
    CHECK(!capability(NULL, "nativesX", 8) && !capability(NULL, "script_tick", 10));
    CHECK(!capability(NULL, "Natives", 7) && !capability(NULL, NULL, 11));
    g_viseOn = 1;
    ol_vise_tick();
    CHECK(ol_vise_init_status() == VISE_OK && VISE_OK == 0);
    CHECK(g_viseOn == 1 && s_ready && !sends);
    CHECK(ol_vise_start_motion(&p) && deck_plugin_stats().active);
    now += 20;
    ol_vise_tick();
    CHECK(ol_vise_last_placement() == VISE_ERR_INVALID_ARG && !sends);
    CHECK(ol_vise_set_entity(17, 29, 3.5f) == VISE_OK);
    CHECK(ol_vise_start_motion(&p));
    CHECK(ol_vise_set_entity(1, 2, 3) == VISE_ERR_UNAVAILABLE);
    now += 20;
    ol_vise_tick();
    CHECK(ol_vise_last_placement() == VISE_OK && sends == 1);
    CHECK(address == 0x6f69ae0 && count == 8);
    CHECK(args[0] == 17 && args[1] == 29);
    CHECK(args[2] == UINT64_C(0xc00000003f828f5c) && args[3] == 0x40600000);
    CHECK(args[4] == 1 && !(args[5] | args[6] | args[7]));
    CHECK(!bad_clock && deck_plugin_stats().ticks == 2);
    g_viseOn = 0;
    ol_vise_tick();
    CHECK(deck_plugin_stats().ticks == 2 && sends == 1);
    printf("GLUE HOST PASS: %u checks\n", checks);
    return 0;
}
