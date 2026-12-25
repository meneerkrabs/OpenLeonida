#include "fallback_board.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    fb_target o; fb_plan p;
    fb_choose(0, 0, 0, &o); assert(o.deck == 0 && o.x == 262.0f && o.y == -320.0f && o.z == 6.0f);
    fb_choose(256.5f, -247.7f, 1, &o); assert(o.deck == 1 && o.z == 36.8f);
    fb_choose(256.5f + 29.0f, -247.7f, 1, &o); assert(o.deck == 1);
    fb_choose(256.5f + 31.0f, -247.7f, 1, &o); assert(o.deck == 0);
    fb_choose(256.5f, -247.7f, 0, &o); assert(o.deck == 0);
    fb_reset(&p);
    assert(fb_request(&p, 0, 0, 0, 1, &o) == 1 && o.deck == 0 && p.stage == 1);
    for (unsigned i = 0; i < 119; ++i) assert(fb_tick(&p, 262, -320, 1, &o) == 0);
    assert(fb_tick(&p, 262, -320, 1, &o) == 1 && o.deck == 1 && p.stage == 2);
    assert(fb_tick(&p, 250, -240, 1, &o) == 0 && p.stage == 0);
    /* near deck request goes direct, no planning */
    assert(fb_request(&p, 256.5f, -247.7f, 37.8f, 1, &o) == 1 && o.deck == 0 && o.x == 262.0f && p.stage == 0);
    /* on the deck the same action goes ashore; near deck at ground level boards */
    assert(fb_request(&p, 256.5f, -247.7f, 10.0f, 1, &o) == 1 && o.deck == 1 && p.stage == 0);
    /* timeout clears a stuck plan */
    fb_reset(&p); fb_request(&p, 0, 0, 0, 1, &o);
    for (unsigned i = 0; i < 1801; ++i) assert(fb_tick(&p, 0, 0, 0, &o) == 0);
    assert(p.stage == 0);
    puts("PASS fallback board plan"); return 0;
}
