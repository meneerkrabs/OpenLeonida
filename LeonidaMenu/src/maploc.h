#ifndef LEONIDA_MAPLOC_H
#define LEONIDA_MAPLOC_H
/* Teleport > Map locations (Leonida v0.6 page 69): the nearest map icons of one class, live from the game's blip
 * pool. Row 0 of the page is the "Show" choice; rows 1..n are the nearest icons with their distance in metres. */
#include <stdbool.h>
#include <stdint.h>
#define MAPLOC_MAX 40
#define MAPLOC_CATS 5
typedef struct { uint32_t hash; float x, y; } MaplocBlip;   /* one pool entry: sprite hash and world x, y */
typedef struct { uint32_t hash; float x, y; } MaplocHit;    /* a selected icon, nearest first */
/* Pure functions (no game access). */
/* Display name of a sprite name the v0.6 way: drop the blip_/ambient_/location_ prefixes, '_' becomes ' ', first
 * letter capitalised. Returns out. */
char* maploc_pretty(char* out, unsigned cap, const char* sprite);
/* 1 when the sprite name belongs to the category (0 Clubs & bars, 1 Missions, 2 Stores, 3 Activities, 4 all). */
bool maploc_in_category(int cat, const char* sprite);
/* Keeps the max nearest blips of the category (by flat distance to px, py) in out, nearest first. A blip whose
 * name_of() returns NULL never matches categories 0..3 and counts as "..." for category 4. Returns how many. */
int maploc_select(const MaplocBlip* blips, int n, int cat, float px, float py, MaplocHit* out, int max,
                  const char* (*name_of)(uint32_t hash, void* ctx), void* ctx);
/* Page state. */
extern int32_t g_maplocCat;                 /* the "Show" choice, 0..4 */
void maploc_reset(void);
void maploc_tick(void);                     /* rescans while the page is open (every 32 frames) or after a change */
int maploc_count(void);                     /* rows of the page: choice + hits, or choice + placeholder */
int maploc_found(void);
bool maploc_get(int row, MaplocHit* out);   /* row 1..found */
const char* maploc_placeholder(void);       /* text of the row shown when nothing was found */
const char* maploc_label(int row, char* out, unsigned cap);  /* "<name>  <distance> m" for the page */
extern const char* const kMaplocCats[MAPLOC_CATS + 1];
#endif
