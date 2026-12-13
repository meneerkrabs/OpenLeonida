#ifndef COMMUNITY_OUTFIT_H
#define COMMUNITY_OUTFIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COMMUNITY_OUTFIT_XML_MAX (64u * 1024u)
#define COMMUNITY_OUTFIT_ITEM_MAX 255u
#define COMMUNITY_OUTFIT_LABEL_CAP 32u /* 31 bytes of UTF-8 plus the NUL */
#define COMMUNITY_OUTFIT_MAX_DEPTH 64u /* open elements at once: the root and ignored ones */

/* <Item> records with a hash in this range are the outfit's tag maps and size value, not clothing
 * (XML_COMMUNITY.md). The codec keeps them as items, in file order, for the caller to tell apart. */
#define COMMUNITY_OUTFIT_TAG_MAP_FIRST 0xF0F10000u
#define COMMUNITY_OUTFIT_TAG_MAP_LAST 0xF0F103FFu

typedef struct {
    uint32_t hash;
    uint32_t variant; /* 0 is the default variant, also what a missing attribute reads as. */
} CommunityOutfitItem;

/* A version-1 <Outfit> file as XML_COMMUNITY.md documents it. The codec checks the file format only:
 * whether the model is one the Model Changer lists, whether base is one of the model's outfits and
 * whether the game knows each item and variant is the caller's check against the game. */
typedef struct {
    uint64_t model;
    /* In file order, including the tag map and size records that follow the clothing items. */
    CommunityOutfitItem items[COMMUNITY_OUTFIT_ITEM_MAX];
    size_t item_count;
    uint32_t base; /* The ready outfit's name hash; meaningful only when has_base. */
    char name[COMMUNITY_OUTFIT_LABEL_CAP];
    char author[COMMUNITY_OUTFIT_LABEL_CAP];
    bool has_base;
    bool has_name;
    bool has_author;
} CommunityOutfit;

_Static_assert(sizeof(CommunityOutfit) == 2128u, "community outfit size");

/* Input excludes a terminating NUL. On failure, *out is unchanged. */
bool community_outfit_parse(const char *xml, size_t len, CommunityOutfit *out);

/* Writes a NUL-terminated document; returns the byte count without the NUL.
 * Returns 0 and leaves the buffer unchanged on failure. No overlapping args. */
size_t community_outfit_write(const CommunityOutfit *preset, char *xml, size_t cap);

#endif
