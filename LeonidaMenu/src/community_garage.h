#ifndef COMMUNITY_GARAGE_H
#define COMMUNITY_GARAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COMMUNITY_GARAGE_XML_MAX (64u * 1024u)
#define COMMUNITY_GARAGE_PART_MAX 250u
#define COMMUNITY_GARAGE_LABEL_CAP 32u
#define COMMUNITY_GARAGE_HANDLING_MARKER UINT32_C(0xFEECF001)
#define COMMUNITY_GARAGE_HANDLING_PREFIX UINT32_C(0xFEEC0000)
#define COMMUNITY_GARAGE_HANDLING_MASK UINT32_C(0xFFFF0000)

typedef struct {
    uint64_t model;
    /* In file order, including reserved FEEC records; these are not game parts. */
    uint32_t parts[COMMUNITY_GARAGE_PART_MAX];
    size_t part_count;
    char name[COMMUNITY_GARAGE_LABEL_CAP];
    char author[COMMUNITY_GARAGE_LABEL_CAP];
    uint8_t neon; /* 0 (also the default) through 10. */
    bool has_name;
    bool has_author;
} CommunityGarage;

/* Input excludes a terminating NUL. On failure, *out is unchanged.
 * XML 1.0/UTF-8; no DTDs, CDATA or processing instructions other than the
 * optional declaration. Spooner vehicle builds are not accepted.
 * Limit: 64 element levels and 128 attributes per tag. */
bool community_garage_parse(const char *xml, size_t len, CommunityGarage *out);

/* Writes a NUL-terminated document; returns the byte count without the NUL.
 * Returns 0 and leaves the buffer unchanged on failure. No overlapping args. */
size_t community_garage_write(const CommunityGarage *preset, char *xml, size_t cap);

enum CommunityGarageHandlingKey {
    COMMUNITY_GARAGE_ENGINE_POWER, COMMUNITY_GARAGE_BRAKE_FORCE,
    COMMUNITY_GARAGE_HANDBRAKE, COMMUNITY_GARAGE_GRIP,
    COMMUNITY_GARAGE_SLIDE_GRIP, COMMUNITY_GARAGE_MASS,
    COMMUNITY_GARAGE_RIDE_HEIGHT, COMMUNITY_GARAGE_STEERING_LOCK,
    COMMUNITY_GARAGE_TOP_SPEED, COMMUNITY_GARAGE_HANDLING_COUNT
};

typedef struct {
    uint16_t present; /* One bit per key. Absent keys request neutral. */
    int16_t value[COMMUNITY_GARAGE_HANDLING_COUNT]; /* Raw: x100 for sliders, % for speed. */
} CommunityGarageHandling;

enum CommunityGarageHandlingStatus {
    COMMUNITY_GARAGE_HANDLING_INVALID = -1,
    COMMUNITY_GARAGE_HANDLING_UNCHANGED = 0,
    COMMUNITY_GARAGE_HANDLING_SAVED = 1
};

/* Projects known records only; the raw list is never modified. No marker means
 * UNCHANGED. Duplicate slider keys with a marker have no defined precedence
 * and return INVALID. Out is written only on SAVED. Neutral values and slider
 * clamps are application policy; the codec does not guess the game's ranges. */
enum CommunityGarageHandlingStatus community_garage_handling(
    const CommunityGarage *preset, CommunityGarageHandling *out);

#endif
