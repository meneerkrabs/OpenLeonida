#include "fallback_board.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    fb_target o;
    fb_choose(0, 0, 0, &o); assert(o.deck == 0 && o.x == 262.0f && o.y == -320.0f && o.z == 6.0f);
    fb_choose(256.5f, -247.7f, 1, &o); assert(o.deck == 1 && o.z == 36.8f);
    fb_choose(256.5f + 29.0f, -247.7f, 1, &o); assert(o.deck == 1);
    fb_choose(256.5f + 31.0f, -247.7f, 1, &o); assert(o.deck == 0);
    fb_choose(256.5f, -247.7f, 0, &o); assert(o.deck == 0);
    puts("PASS fallback board target"); return 0;
}
