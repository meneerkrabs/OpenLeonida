/* Teleport > Map locations: pure half (contract: maploc.h). Freestanding. */
#include "maploc.h"
extern void *malloc(unsigned long);
#include <stddef.h>

static const char* const kClubs[] = {"strip", "club", "nightclub", "bar", 0};
static const char* const kMissions[] = {"mission", 0};
static const char* const kStores[] = {"store", 0};
static const char* const kActivities[] = {"activity", 0};
static const char* const* const kTokens[MAPLOC_CATS] = {kClubs, kMissions, kStores, kActivities, 0};
const char* const kMaplocCats[MAPLOC_CATS + 1] = {"Clubs & bars", "Missions", "Stores", "Activities", "All map icons", 0};

static bool starts(const char* s, const char* p)
{
	while (*p) if (*s++ != *p++) return false;
	return true;
}
static bool contains(const char* s, const char* t)
{
	for (; *s; ++s) if (starts(s, t)) return true;
	return false;
}
char* maploc_pretty(char* out, unsigned cap, const char* sprite)
{
	static const char* const prefixes[] = {"blip_", "ambient_", "location_"};
	const char* s = sprite ? sprite : "";
	bool again = true;
	while (again) {
		again = false;
		for (unsigned i = 0; i < 3; ++i) if (starts(s, prefixes[i])) { s += 5 + (i == 1 ? 3 : i == 2 ? 4 : 0); again = true; }
	}
	unsigned o = 0;
	for (unsigned i = 0; s[i] && o + 1 < cap; ++i) {
		char c = s[i] == '_' ? ' ' : s[i];
		if (o == 0 && c >= 'a' && c <= 'z') c -= 'a' - 'A';
		out[o++] = c;
	}
	out[o] = 0;
	return out;
}
bool maploc_in_category(int cat, const char* sprite)
{
	if (cat < 0 || cat >= MAPLOC_CATS) return false;
	if (cat == 4) return true;
	if (!sprite || !*sprite) return false;
	for (const char* const* t = kTokens[cat]; *t; ++t) if (contains(sprite, *t)) return true;
	return false;
}
static void insert(MaplocHit* out, int* n, int max, MaplocHit h, float d, float* dist)
{
	if (*n >= max) { if (dist[*n - 1] <= d) return; }   /* full and farther than the worst kept: drop */
	else ++*n;
	int i = *n - 1;
	for (; i > 0 && dist[i - 1] > d; --i) { dist[i] = dist[i - 1]; out[i] = out[i - 1]; }
	dist[i] = d; out[i] = h;
}
int maploc_select(const MaplocBlip* blips, int n, int cat, float px, float py, MaplocHit* out, int max,
                  const char* (*name_of)(uint32_t hash, void* ctx), void* ctx)
{
	float dist[MAPLOC_MAX];
	int found = 0;
	if (max > MAPLOC_MAX) max = MAPLOC_MAX;
	for (int i = 0; i < n && blips; ++i) {
		if (!blips[i].hash) continue;
		const char* name = name_of ? name_of(blips[i].hash, ctx) : "...";
		if (!maploc_in_category(cat, name)) continue;
		float dx = blips[i].x - px, dy = blips[i].y - py;
		MaplocHit h = {blips[i].hash, blips[i].x, blips[i].y};
		insert(out, &found, max, h, dx * dx + dy * dy, dist);
	}
	return found;
}

/* ---- page state ------------------------------------------------------------------------------------------- */
int32_t g_maplocCat;
static MaplocHit hits[MAPLOC_MAX];
static int found;
static bool scanned;
static int32_t last_cat = -1;
static unsigned last_frame;
static float player_x, player_y;
/* filled by maploc_game.c: the pool entries right now */
int maploc_game_blips(MaplocBlip* out, int max);
bool maploc_game_player(float* x, float* y);
/* filled by maploc_name.c: sprite hash -> sprite name */
const char* maploc_sprite_name(uint32_t hash, void* ctx);
void maploc_reset(void) { found = 0; scanned = false; last_cat = -1; }
void maploc_tick(void)
{
	extern int32_t g_page;
	extern unsigned g_frame;
	if (g_maplocCat < 0) g_maplocCat = 0;
	if (g_maplocCat >= MAPLOC_CATS) g_maplocCat = MAPLOC_CATS - 1;
	/* rescan right after a change of class, otherwise every 32 frames while the page is open */
	bool due = last_cat != g_maplocCat || (g_page == 49 && !(g_frame & 31) && g_frame != last_frame);
	if (last_cat != g_maplocCat) scanned = false;
	if (!due || !maploc_game_player(&player_x, &player_y)) return;
	static MaplocBlip *blips;
	if (!blips) blips = (MaplocBlip *)malloc(4096 * sizeof(MaplocBlip));
	if (!blips) return;
	int n = maploc_game_blips(blips, 4096);
	found = maploc_select(blips, n, (int)g_maplocCat, player_x, player_y, hits, MAPLOC_MAX, maploc_sprite_name, 0);
	scanned = true; last_cat = g_maplocCat; last_frame = g_frame;
	/* the rows changed: make the page redraw its labels (gfx_tick.c caches them per revision) */
	extern int32_t g_rev;
	if (g_page == 49) ++g_rev;
}
int maploc_found(void) { return found; }
int maploc_count(void) { return found ? found + 1 : 2; }
bool maploc_get(int row, MaplocHit* out) { return row >= 1 && row <= found && out ? (*out = hits[row - 1], true) : false; }
const char* maploc_placeholder(void) { return scanned ? "None on the map" : "Looking..."; }
const char* maploc_label(int row, char* out, unsigned cap)
{
	MaplocHit h;
	if (!maploc_get(row, &h) || cap < 4) { if (cap) out[0] = 0; return out; }
	maploc_pretty(out, cap, maploc_sprite_name(h.hash, 0));
	unsigned o = 0;
	while (out[o]) ++o;
	if (o + 2 < cap) { out[o++] = ' '; out[o++] = ' '; out[o] = 0; }
	/* distance in whole metres by an integer binary search on the squared distance (no float -> int casts) */
	float d = h.x - player_x, e = h.y - player_y;
	float dist = d * d + e * e;
	unsigned lo = 0, hi = 100000;
	for (unsigned it = 0; it < 34; ++it) { unsigned mid = (lo + hi) / 2; if ((float)mid * (float)mid < dist) lo = mid + 1; else hi = mid; }
	unsigned metres = (lo + hi) / 2;
	char digits[12]; int k = 0;
	do { digits[k++] = (char)('0' + metres % 10); metres /= 10; } while (metres);
	while (k && o + 1 < cap) out[o++] = digits[--k];
	if (o + 3 < cap) { out[o++] = ' '; out[o++] = 'm'; }
	out[o] = 0;
	return out;
}
