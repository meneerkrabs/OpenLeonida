#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <stdint.h>

extern char *ol_shim_getenv(const char *);
extern float ol_shim_strtof(const char *, char **);
extern int ol_shim_snprintf(char *, size_t, const char *, ...);
extern long ol_shim_lround(double);
extern long ol_shim_lroundf(float);

static int checks, passed;
#define CHECK(expr) do { ++checks; if (expr) ++passed; else fprintf(stderr, "shim fail line %d: %s\n", __LINE__, #expr); } while (0)

static void check_format(const char *fmt, int a, int b, int c, size_t cap)
{
    char actual[256], expected[256];
    memset(actual, 0x55, sizeof actual);
    memset(expected, 0x55, sizeof expected);
    int ar = ol_shim_snprintf(actual, cap, fmt, a, b, c);
    int er = snprintf(expected, cap, fmt, a, b, c);
    CHECK(ar == er && memcmp(actual, expected, sizeof actual) == 0);
}

int main(void)
{
    CHECK(ol_shim_getenv("VISE_HALFHP_RATIO") == NULL);
    const char *numbers[] = {"0e9999", ".", "-.e9", "2.e+foo", "5E-1", "1.25e+2!",
        "3.4028234e38", "1.17549435e-38", "1.40129846e-45", "-1e-80", "1e90",
        "", "abc", "  -", "  +.5x", "0", "-0", "0.5", "1.25", "10e2!", "1e", "-2.5e-2", "  100.0 end", "10000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e-100"};
    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; ++i) {
        char *a, *b;
        float av = ol_shim_strtof(numbers[i], &a);
        float bv = strtof(numbers[i], &b);
        CHECK(a - numbers[i] == b - numbers[i] && av == bv && signbit(av) == signbit(bv));
    }
    const double rounds[] = {0, 0.5, -0.5, 0.49999999999999994, -0.49999999999999994,
        1.5, -1.5, 8388608.5, 4503599627370495.5, 4503599627370497.0, 4503599627370495.0, 4503599627370496.0,
        -4503599627370496.0, 9223372036854774784.0};
    for (size_t i = 0; i < sizeof rounds / sizeof *rounds; ++i)
        CHECK(ol_shim_lround(rounds[i]) == lround(rounds[i]));
    const float frounds[] = {0, 0.5f, -0.5f, 0.49999997f, 8388607.5f, 8388609.0f, 8388607.0f, 8388608.0f, -8388608.0f};
    for (size_t i = 0; i < sizeof frounds / sizeof *frounds; ++i)
        CHECK(ol_shim_lroundf(frounds[i]) == lroundf(frounds[i]));
    CHECK(ol_shim_lround(0x1p63) == LONG_MIN);
    CHECK(ol_shim_lround(-0x1.0000000000001p63) == LONG_MIN);
    CHECK(ol_shim_lroundf(NAN) == LONG_MIN);
    CHECK(ol_shim_lroundf(0x1p63f) == LONG_MIN);
    CHECK(ol_shim_lround(NAN) == LONG_MIN);
    CHECK(ol_shim_lround(INFINITY) == LONG_MIN);
    CHECK(ol_shim_lround(-INFINITY) == LONG_MIN);
    check_format("halfhp: game max health %d, health capped at %d (health now %d)", 200, 100, 180, 200);
    check_format("halfhp: loaded, max health x %d/100%.0d%.0d", 50, 0, 0, 200);
    check_format("%d %% %.0d", -123, 0, 0, 0);
    check_format("%d %% %.0d", -123, 0, 0, 1);
    check_format("%d %% %.0d", -123, 0, 0, 5);
    check_format("%d %% %.0d", INT_MIN, 0, 0, 256);
    check_format("%.d", 0, 0, 0, 20);
    check_format("%.100000d", 7, 0, 0, 20);
    CHECK(ol_shim_snprintf(NULL, 0, "%.8d", -3) == 9);
    check_format("a%.8d%%", -3, 0, 0, 9);
    char invalid[16] = "untouched";
    CHECK(ol_shim_snprintf(invalid, sizeof invalid, "bad %x", 1) == -1 && strcmp(invalid, "untouched") == 0);
    CHECK(ol_shim_snprintf(invalid, sizeof invalid, "bad %d %q", 1, 2) == -1 && strcmp(invalid, "untouched") == 0);
    CHECK(ol_shim_snprintf(invalid, sizeof invalid, "bad %") == -1 && strcmp(invalid, "untouched") == 0);
    printf("SHIM CHECKS: %d/%d\n", passed, checks);
    return passed != checks;
}
