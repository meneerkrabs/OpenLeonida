#include "ship_link.h"
#include "fx.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Alignas(8) uint8_t ol_scratch[0x400];
static unsigned child_type, parent_type, attach_calls;
static int seated, far_object;
int fx_player(FxEntity *out) { *out = (FxEntity){{1, 33}}; return 1; }
int fx_coords(FxEntity e, FxVec3 *out)
{
    *out = (FxVec3){e.slot[1] == 11 && far_object ? 20 : 1, 1, 1};
    return 1;
}
int spooner_effects_entry(int index, FxEntity *out)
{
    if (index != 0) return 0;
    *out = (FxEntity){{1, 11}};
    return 1;
}
void fx_sound_ok(void) {}
void fx_sound_fail(void) {}
uint64_t fx_xy(float x, float y) { (void)x; (void)y; return 0; }
uint64_t fx_float(float x) { (void)x; return 0; }
void fx_native(uintptr_t handler, const uint64_t *a, int n, uint64_t out[4])
{
    if (handler == 0x6eeeb50) {
        assert(n == 3 && a[1] == 33 && a[2] == 0);
        out[0] = seated ? 1 : 0;
        out[1] = seated ? 22 : 0;
    } else if (handler == 0x6f5ba70) {
        assert(n == 2 && out);
        out[0] = a[1] == 11 ? child_type : parent_type;
    } else {
        assert(handler == 0x6f63bb0 && n == 14);
        assert(a[0] == 1 && a[1] == 11 && a[2] == 1 && a[3] == 22);
        ++attach_calls;
    }
}
static int submit(uint64_t parent)
{
    const uint32_t header[] = {0x53484c4b, 1, 0, 0};
    const uint64_t pair[] = {1, 11, 1, parent};
    int32_t answer;
    memcpy(ol_scratch + 0x380, header, sizeof header);
    memcpy(ol_scratch + 0x390, pair, sizeof pair);
    ship_link_tick();
    memcpy(&answer, ol_scratch + 0x388, sizeof answer);
    return answer;
}
int main(void)
{
    child_type = 3;
    parent_type = 1;
    assert(submit(22) < 0 && attach_calls == 0);
    parent_type = 2;
    child_type = 0;
    assert(submit(22) < 0 && attach_calls == 0);
    child_type = 3;
    assert(submit(11) < 0 && attach_calls == 0);
    assert(submit(22) == 1 && attach_calls == 1);
    ship_link_tick();
    assert(attach_calls == 1);
    ship_link_queue_current();
    ship_link_tick();
    assert(attach_calls == 1);
    seated = 1;
    far_object = 1;
    ship_link_queue_current();
    ship_link_tick();
    assert(attach_calls == 1);
    far_object = 0;
    ship_link_queue_current();
    assert(attach_calls == 1);
    ship_link_tick();
    assert(attach_calls == 2);
    ship_link_tick();
    assert(attach_calls == 2);
    puts("ship_link: only object-to-vehicle requests submitted; no duplicate dispatch");
    return 0;
}
