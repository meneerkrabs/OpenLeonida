#include <stddef.h>
#include <stdint.h>

extern int memcmp(const void *, const void *, size_t);

int bcmp(const void *a, const void *b, size_t n)
{
    return memcmp(a, b, n);
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    if ((uintptr_t)d < (uintptr_t)s) {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    } else {
        while (n) {
            --n;
            d[n] = s[n];
        }
    }
    return dst;
}
