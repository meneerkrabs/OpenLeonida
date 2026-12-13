#ifndef COMMUNITY_MAP_H
#define COMMUNITY_MAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COMMUNITY_MAP_XML_MAX (384u * 1024u)
#define COMMUNITY_MAP_PROP_MAX 32u
#define COMMUNITY_MAP_LABEL_CAP 32u
/* Preserve community labels longer than the in-game 23-character display limit. */
#define COMMUNITY_MAP_HASH_NAME_CAP 64u
/* Exact decimal fixed point (metres, degrees, and scale). */
#define COMMUNITY_MAP_UNIT INT64_C(100000000000000)

typedef struct {
    uint64_t model_hash;
    uint64_t initial_handle; /* Magnitude; zero is distinct from absent. */
    int64_t position[3];    /* X, Y, Z. */
    int64_t rotation[3];    /* Pitch, Roll, Yaw. */
    int64_t scale;          /* Default COMMUNITY_MAP_UNIT. */
    char hash_name[COMMUNITY_MAP_HASH_NAME_CAP];
    bool has_initial_handle;
    bool handle_negative;
    bool has_hash_name;
    bool frozen;
    bool visible;          /* Default true. */
    bool invincible;
    bool collision_proof;  /* true means collision is OFF. */
} CommunityMapProp;

typedef struct {
    size_t prop_count;
    int64_t reference[3]; /* Absolute X, Y, Z; not an offset from the props. */
    CommunityMapProp props[COMMUNITY_MAP_PROP_MAX];
    char name[COMMUNITY_MAP_LABEL_CAP];
    char author[COMMUNITY_MAP_LABEL_CAP];
    bool has_reference;
    bool has_name;
    bool has_author;
} CommunityMap;

typedef enum {
    COMMUNITY_MAP_OK = 0,
    COMMUNITY_MAP_INVALID,
    COMMUNITY_MAP_UNSUPPORTED_TYPE,
    COMMUNITY_MAP_UNSUPPORTED_ATTACHMENT,
    COMMUNITY_MAP_UNSUPPORTED_FIELD,
    COMMUNITY_MAP_LIMIT
} CommunityMapStatus;

/* Input excludes a terminating NUL. On failure, *out is unchanged. No I/O,
 * model lookup, dynamic allocation or overlapping arguments. Accepts XML 1.0
 * UTF-8 (optional BOM/declaration, comments, standard/numeric entities), not
 * DTDs, namespaces, other processing instructions or CDATA. This subset rejects
 * unknown fields instead of dropping them, and reports non-object types and
 * attached props explicitly. No silent truncation/rounding: decoded labels must
 * fit and numbers must be exactly representable in COMMUNITY_MAP_UNIT (up to
 * 14 fractional places after decimal exponent adjustment; otherwise LIMIT).
 * Scalar text is limited to 128 decoded bytes (before trimming). */
CommunityMapStatus community_map_parse(const char *xml, size_t len, CommunityMap *out);

/* Canonical version-1 XML. Returns bytes written excluding the trailing NUL,
 * or 0 with buffer unchanged for invalid data or insufficient capacity.
 * No overlapping arguments. Unset optional fields are ignored. */
size_t community_map_write(const CommunityMap *map, char *xml, size_t cap);

#endif
