#ifndef COMMUNITY_FAVORITES_H
#define COMMUNITY_FAVORITES_H

#include <stddef.h>
#include <stdint.h>

#define COMMUNITY_FAVORITES_TEXT_CAP 32u
#define COMMUNITY_FAVORITES_MAX_MODELS 255u
#define COMMUNITY_FAVORITES_MAX_XML (64u * 1024u)
#define COMMUNITY_FAVORITES_MAX_DEPTH 64u /* includes the root and ignored elements */

/* The codec preserves hash order and duplicates; it does not check game registries. */
typedef struct {
	char name[COMMUNITY_FAVORITES_TEXT_CAP];
	char author[COMMUNITY_FAVORITES_TEXT_CAP];
	unsigned count;
	uint64_t hashes[COMMUNITY_FAVORITES_MAX_MODELS];
} CommunityFavorites;

/* Parse a UTF-8 byte span (no trailing NUL required). Accept a Favorites root
 * with optional version="1" and at least one direct, self-closing Model child.
 * Comments and unknown elements/attributes are ignored. No DTD, processing
 * instructions (other than the XML declaration), or CDATA. Return 1 on success,
 * otherwise 0 with count/name/author reset. Only hashes below count are valid.
 * Missing labels are empty; file-name fallback is the caller's job. Buffers
 * must not overlap. */
int community_favorites_parse(const char* xml, size_t len, CommunityFavorites* out);

/* Write UTF-8 Favorites v1 XML. Return bytes written excluding the trailing NUL.
 * Return 0 on invalid input or insufficient space, setting xml[0] to NUL if
 * possible. Input labels must be NUL-terminated within their fields. Buffers
 * must not overlap. */
size_t community_favorites_write(const CommunityFavorites* favorites, char* xml, size_t cap);

#endif
