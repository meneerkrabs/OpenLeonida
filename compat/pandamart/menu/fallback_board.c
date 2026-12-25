#include "fallback_board.h"
#include <stddef.h>
#define FB_PIER_X 262.0f
#define FB_PIER_Y (-320.0f)
#define FB_PIER_Z 6.0f
#define FB_DECK_X 256.5f
#define FB_DECK_Y (-247.7f)
#define FB_DECK_Z 36.8f
#define FB_WAIT_TICKS 120u
#define FB_TIMEOUT_TICKS 1800u
static int near_deck(float px, float py) {
    float dx = px - FB_DECK_X, dy = py - FB_DECK_Y;
    return dx * dx + dy * dy < 900.0f;
}
static int near_pier(float px, float py) {
    float dx = px - FB_PIER_X, dy = py - FB_PIER_Y;
    return dx * dx + dy * dy < 64.0f;
}
static void set_deck(fb_target *o) { o->x = FB_DECK_X; o->y = FB_DECK_Y; o->z = FB_DECK_Z; o->deck = 1; }
static void set_pier(fb_target *o) { o->x = FB_PIER_X; o->y = FB_PIER_Y; o->z = FB_PIER_Z; o->deck = 0; }
void fb_reset(fb_plan *p) { if (p) { p->stage = 0; p->ticks = 0; } }
void fb_choose(float px, float py, int have_player, fb_target *out) {
    if (!out) return;
    if (have_player && near_deck(px, py)) set_deck(out); else set_pier(out);
}
int fb_request(fb_plan *p, float px, float py, float pz, int have_player, fb_target *out) {
    if (!p || !out) return 0;
    if (have_player && near_deck(px, py)) {
        if (pz >= FB_DECK_Z - 5.0f) { set_pier(out); fb_reset(p); return 1; } /* go ashore */
        set_deck(out); fb_reset(p); return 1;
    }
    set_pier(out); p->target = *out; p->stage = 1; p->ticks = 0; return 1;
}
int fb_tick(fb_plan *p, float px, float py, int have_player, fb_target *out) {
    if (!p || !out || p->stage == 0) return 0;
    if (++p->ticks > FB_TIMEOUT_TICKS) { fb_reset(p); return 0; }
    if (p->stage == 1) {
        if (have_player && near_pier(px, py) && p->ticks >= FB_WAIT_TICKS) {
            set_deck(out); p->target = *out; p->stage = 2; p->ticks = 0; return 1;
        }
        return 0;
    }
    /* deck teleport issued: clear once the player is on/near the deck */
    if (have_player && near_deck(px, py)) fb_reset(p);
    return 0;
}
