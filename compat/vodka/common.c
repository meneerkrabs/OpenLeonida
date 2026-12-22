/* Shared validation for borrowed C strings; counts bytes, not glyphs. */
#include "internal.h"
#include <limits.h>
#include <string.h>

int vw_next_id(void)
{
    static int last; /* participant only, never recycle across reloads */
    return last == INT_MAX ? 0 : ++last;
}

bool vw_text(const char *text, size_t max, bool printable)
{
    if (!text) return false;
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        if (!max--) return false;
        unsigned c = *p++;
        if (c < 0x80) {
            if (printable && (c < 32 || c == 127)) return false;
            continue;
        }
        if (c < 0xc2 || c > 0xf4) return false;
        unsigned extra = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        /* Exclude overlong sequences, surrogates and values above U+10FFFF. */
        if ((c == 0xe0 && *p < 0xa0) || (c == 0xed && *p >= 0xa0) ||
            (c == 0xf0 && *p < 0x90) || (c == 0xf4 && *p >= 0x90)) return false;
        if (printable && c == 0xc2 && *p < 0xa0) return false;
        while (extra--) if (!max-- || (*p++ & 0xc0) != 0x80) return false;
    }
    return true;
}

void vw_copy_text(char *out, int cap, const char *src)
{
    if (!out || cap <= 0) return;
    size_t n = strlen(src);
    if (n >= (size_t)cap) {
        n = (size_t)cap - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n;
    }
    memcpy(out, src, n);
    out[n] = 0;
}
