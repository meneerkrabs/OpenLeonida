/* Host test: Map locations core (pretty names, classes, nearest selection, labels) with the game half stubbed. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/maploc.h"

/* ---- stubs for the game half ---- */
static MaplocBlip g_blips[64];
static int g_n;
static float g_px, g_py;
unsigned g_frame;      /* the menu globals the tick reads */
int32_t g_page;
int32_t g_rev;
int maploc_game_blips(MaplocBlip* out, int max) { int n = g_n < max ? g_n : max; memcpy(out, g_blips, (size_t)n * sizeof *out); return n; }
bool maploc_game_player(float* x, float* y) { *x = g_px; *y = g_py; return true; }
static const char* names(MaplocBlip* b) { (void)b; return 0; }
static const char* sprites[] = {"blip_ambient_store_gun_range", "blip_mission_marker", "blip_ambient_activity_tennis", "blip_store_gun_range", "blip_house", "blip_strip_club_vip", "blip_ambient_location_bar_dive"};
static const char* sprite_name(uint32_t hash, void* ctx) { (void)ctx; return hash < 7 ? sprites[hash] : 0; }
const char* maploc_sprite_name(uint32_t hash, void* ctx) { return sprite_name(hash, ctx); }

int main(void)
{
	char buf[96];
	assert(!strcmp(maploc_pretty(buf, sizeof buf, "blip_ambient_location_nightclub_thevault"), "Nightclub thevault"));
	assert(!strcmp(maploc_pretty(buf, sizeof buf, "blip_store_gun_range"), "Store gun range"));
	assert(!strcmp(maploc_pretty(buf, sizeof buf, "blip_ambient_bar_dive"), "Bar dive"));
	assert(!strcmp(maploc_pretty(buf, 6, "blip_ambient_bar_dive"), "Bar d"));
	assert(!strcmp(maploc_pretty(buf, sizeof buf, 0), ""));
	assert(maploc_in_category(0, "blip_location_nightclub_n1n") && maploc_in_category(0, "blip_ambient_location_bar_dive") && maploc_in_category(0, "blip_strip_club_vip"));
	assert(!maploc_in_category(0, "blip_ambient_store_gun_range") && !maploc_in_category(1, "blip_location_nightclub_n1n"));
	assert(maploc_in_category(1, "blip_mission_marker") && maploc_in_category(2, "blip_ambient_store_gun_range") && maploc_in_category(3, "blip_ambient_activity_tennis"));
	assert(maploc_in_category(4, "blip_house") && !maploc_in_category(5, "blip_house"));   /* class 4 takes unnamed sprites too */
	/* class 0..3 never takes an unnamed sprite; class 4 does and shows it as "..." */
	MaplocHit hits[MAPLOC_MAX];
	MaplocBlip unnamed = {99, 1, 1};
	assert(maploc_select(&unnamed, 1, 0, 0, 0, hits, MAPLOC_MAX, sprite_name, 0) == 0);
	assert(maploc_select(&unnamed, 1, 4, 0, 0, hits, MAPLOC_MAX, sprite_name, 0) == 1 && hits[0].hash == 99);
	/* nearest first, flat distance, at most max, hash 0 skipped */
	MaplocBlip blips[] = {{6, 30, 40}, {0, 1, 1}, {1, 300, 400}, {6, 1, 0}, {5, 3, 4}};
	int n = maploc_select(blips, 5, 0, 0, 0, hits, 2, sprite_name, 0);
	assert(n == 2 && hits[0].x == 1 && hits[0].y == 0 && hits[1].x == 3 && hits[1].y == 4);
	n = maploc_select(blips, 5, 4, 0, 0, hits, MAPLOC_MAX, sprite_name, 0);
	assert(n == 4 && hits[0].y == 0 && hits[1].x == 3 && hits[2].x == 30 && hits[3].x == 300);

	/* page state through the tick */
	maploc_reset(); g_frame = 0; g_page = 49;
	assert(maploc_count() == 2 && !strcmp(maploc_placeholder(), "Looking..."));
	memcpy(g_blips, blips, sizeof blips); g_n = 5; g_px = 0; g_py = 0; g_maplocCat = 4;
	maploc_tick();
	assert(g_rev == 1);                                        /* the page redraws after a scan */
	assert(maploc_count() == 5 && maploc_found() == 4 && maploc_get(1, &hits[0]) && !maploc_get(0, &hits[0]) && !maploc_get(5, &hits[0]));
	maploc_label(1, buf, sizeof buf); assert(!strcmp(buf, "Bar dive  1 m"));
	maploc_label(2, buf, sizeof buf); assert(!strcmp(buf, "Strip club vip  5 m"));
	maploc_label(3, buf, sizeof buf); assert(!strcmp(buf, "Bar dive  50 m"));
	maploc_label(4, buf, sizeof buf); assert(!strcmp(buf, "Mission marker  500 m"));
	maploc_label(9, buf, sizeof buf); assert(buf[0] == 0);
	/* nothing of the class: one placeholder row */
	g_maplocCat = 1; maploc_tick();
	assert(maploc_count() == 2 && !strcmp(maploc_placeholder(), "None on the map"));
	/* a class change is scanned at once; otherwise only every 32 frames on the page */
	g_n = 0; g_maplocCat = 4; g_frame = 1; maploc_tick(); assert(maploc_found() == 0);
	g_blips[0] = (MaplocBlip){2, 9, 9}; g_n = 1; g_frame = 2; maploc_tick(); assert(maploc_found() == 0);
	g_frame = 32; maploc_tick(); assert(maploc_found() == 1);
	g_frame = 33; g_blips[0] = (MaplocBlip){2, 9, 9}; g_n = 0; maploc_tick(); assert(maploc_found() == 1);
	g_page = 0; g_frame = 64; maploc_tick(); assert(maploc_found() == 1);
	g_maplocCat = 3; maploc_tick(); assert(maploc_found() == 0 && maploc_count() == 2);
	(void)names;
	printf("maploc ok\n");
	return 0;
}
