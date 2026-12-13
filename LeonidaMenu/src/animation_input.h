#ifndef LEONIDA_ANIMATION_INPUT_H
#define LEONIDA_ANIMATION_INPUT_H

#include <stddef.h>

/* Local byte limit, not a claim about v0.6's byte limit. */
#define OL_ANIMATION_INPUT_MAX_BYTES 159

typedef struct OlAnimationInput {
    char dict[OL_ANIMATION_INPUT_MAX_BYTES + 1];
    char clip[OL_ANIMATION_INPUT_MAX_BYTES + 1];
} OlAnimationInput;

/* parity/v06/ANIMATIONS.md and the local v06-disasm.txt confirm the typed
 * path splits at the first ASCII space, skips more ASCII spaces, and requires
 * a nonempty clip remainder. That split does not establish which names the
 * game accepts or how surrounding input stages handle other characters.
 *
 * This conservative grammar is [A-Za-z0-9_@]+ ' '+ [A-Za-z0-9_@]+.
 * No surrounding whitespace, extra tokens, or embedded NULs are accepted.
 * Pass the exact byte count (excluding any terminator); no NUL is required.
 * The input and output must not overlap. On success returns 1 and writes
 * two NUL-terminated, case-preserving names; on failure returns 0 and leaves
 * out unchanged. Does not check whether either name exists in the game.
 */
int ol_animation_input_parse(const char *text, size_t len, OlAnimationInput *out);

#endif