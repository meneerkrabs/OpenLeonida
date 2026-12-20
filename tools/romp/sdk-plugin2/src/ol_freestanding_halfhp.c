/* Kleine, PS5-only libc-subset voor de ongewijzigde halfhp-plugin. */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <limits.h>

char *getenv(const char *name)
{
    (void)name;
    return NULL; /* De payload heeft geen procesomgeving. */
}

static int digit(char c) { return c >= '0' && c <= '9'; }

float strtof(const char *s, char **end)
{
    const char *p = s;
    while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
    int neg = (*p == '-');
    if (*p == '-' || *p == '+') ++p;
    double value = 0.0;
    int exp = 0, significant = 0, seen = 0;
    /* Alleen de eerste significante cijfers bewaren. De overige gehele
       cijfers verschuiven de exponent. Zo loopt de mantisse niet over. */
    while (digit(*p)) {
        int d = *p++ - '0';
        seen = 1;
        if (significant < 17) {
            if (significant || d) { value = value * 10.0 + d; ++significant; }
        } else if (exp < 10000) ++exp;
    }
    if (*p == '.') {
        ++p;
        while (digit(*p)) {
            int d = *p++ - '0';
            seen = 1;
            if (significant < 17) {
                if (significant || d) { value = value * 10.0 + d; ++significant; }
                if (exp > -10000) --exp;
            }
        }
    }
    if (!seen) {
        if (end) *end = (char *)s;
        return 0.0f;
    }
    if (*p == 'e' || *p == 'E') {
        const char *mark = p++;
        int expneg = (*p == '-');
        if (*p == '-' || *p == '+') ++p;
        if (digit(*p)) {
            int e = 0;
            while (digit(*p)) { if (e < 10000) e = e * 10 + (*p - '0'); ++p; }
            exp += expneg ? -e : e;
        } else p = mark;
    }
    /* Beperk het werk bij extreem lange exponenten. */
    if (exp > 400) exp = 400;
    if (exp < -400) exp = -400;
    while (exp > 0) { value *= 10.0; --exp; }
    while (exp < 0) { value /= 10.0; ++exp; }
    if (end) *end = (char *)p;
    return (float)(neg ? -value : value);
}

static long round_double(double x)
{
    /* NaN en buiten bereik krijgen de gedocumenteerde sentinel LONG_MIN. */
    if (x != x || x >= 0x1p63 || x < -0x1p63) return LONG_MIN;
    if (x >= 0x1p52 || x <= -0x1p52) return (long)x;
    long whole = (long)x;
    double fraction = x - (double)whole;
    if (fraction >= 0.5) return whole + 1;
    if (fraction <= -0.5) return whole - 1;
    return whole;
}

long lround(double x) { return round_double(x); }
long lroundf(float x) { return round_double((double)x); }

int snprintf(char *dst, size_t cap, const char *fmt, ...)
{
    /* Valideer eerst het hele formaat zodat een ongeldige conversie niets schrijft. */
    for (const char *p = fmt; *p; ++p) {
        if (*p != '%') continue;
        ++p;
        if (*p == '%') continue;
        if (*p == '.') {
            ++p;
            while (digit(*p)) ++p;
        }
        if (*p != 'd') return -1;
    }
    va_list ap;
    va_start(ap, fmt);
    size_t count = 0;
#define PUT(ch) do { if (count < cap && count + 1 < cap) dst[count] = (ch); ++count; } while (0)
    for (const char *p = fmt; *p; ++p) {
        if (*p != '%') { PUT(*p); continue; }
        ++p;
        if (*p == '%') { PUT('%'); continue; }
        size_t precision = 0;
        int specified = 0;
        if (*p == '.') {
            specified = 1;
            ++p;
            while (digit(*p)) {
                if (precision <= (size_t)INT_MAX)
                    precision = precision * 10 + (unsigned)(*p - '0');
                ++p;
            }
        }
        int v = va_arg(ap, int);
        uint32_t mag = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
        char digits[10];
        unsigned n = 0;
        if (mag || !specified || precision) do { digits[n++] = (char)('0' + mag % 10); mag /= 10; } while (mag);
        if (v < 0) PUT('-');
        if (precision > n) {
            size_t zeros = precision - n;
            size_t room = count < cap ? cap - count - 1 : 0;
            for (size_t i = 0; i < zeros && i < room; ++i) dst[count + i] = '0';
            count += zeros;
        }
        while (n) { --n; PUT(digits[n]); }
    }
    va_end(ap);
    if (cap) dst[count < cap ? count : cap - 1] = '\0';
#undef PUT
    return count > INT_MAX ? -1 : (int)count;
}
