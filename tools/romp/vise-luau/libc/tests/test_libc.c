/* Hosttest voor ol_freestanding_luau_libc.c (x86-64, shim-symbolen met prefix olt_; referentie = systeem-libm/libc). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <ctype.h>
int olt_isprint_dummy(int);
int vwrap(char *, size_t, const char *, ...);
#define REFF(n) static double (*REF_##n)(double) = n;
REFF(sin) REFF(cos) REFF(tan) REFF(asin) REFF(acos) REFF(atan) REFF(sinh) REFF(cosh) REFF(tanh) REFF(exp) REFF(log) REFF(log2) REFF(log10)
static double (*REF_atan2)(double, double) = atan2, (*REF_pow)(double, double) = pow, (*REF_fmod)(double, double) = fmod;
static double (*REF_strtod)(const char *, char **) = 0;
double olt_sin(double), olt_cos(double), olt_tan(double), olt_asin(double), olt_acos(double), olt_atan(double), olt_sinh(double), olt_cosh(double), olt_tanh(double), olt_exp(double), olt_log(double), olt_log2(double), olt_log10(double);
double olt_atan2(double, double), olt_pow(double, double), olt_fmod(double, double), olt_frexp(double, int *), olt_ldexp(double, int), olt_modf(double, double *), olt_strtod(const char *, char **), olt_difftime(long long, long long);
void *olt_malloc(size_t), *olt_realloc(void *, size_t), *olt_calloc(size_t, size_t), *olt_memchr(const void *, int, size_t), *olt_memmove(void *, const void *, size_t), *olt_memset(void *, int, size_t), *olt_memcpy(void *, const void *, size_t);
void olt_free(void *), olt_abort(void); int olt_memcmp(const void *, const void *, size_t);
int olt_snprintf(char *, size_t, const char *, ...), olt_vsnprintf(char *, size_t, const char *, va_list), olt_fprintf(void *, const char *, ...), olt_fputc(int, void *);
size_t olt_fwrite(const void *, size_t, size_t, void *), olt_strlen(const char *), olt_strcspn(const char *, const char *), olt_strftime(char *, size_t, const char *, const void *);
char *olt_strchr(const char *, int), *olt_strcat(char *, const char *), *olt_strncat(char *, const char *, size_t), *olt_strncpy(char *, const char *, size_t), *olt_strpbrk(const char *, const char *);
int olt_strcmp(const char *, const char *);
unsigned long olt_strtoul(const char *, char **, int); unsigned long long olt_strtoull(const char *, char **, int);
int olt_setjmp(void *); void olt_longjmp(void *, int) __attribute__((noreturn));
int olt_isalnum(int), olt_isalpha(int), olt_iscntrl(int), olt_isgraph(int), olt_islower(int), olt_ispunct(int), olt_isspace(int), olt_isupper(int), olt_isxdigit(int), olt_tolower(int), olt_toupper(int);
long long olt_time(long long *); int olt_clock(void); int olt_clock_gettime(int, void *);
void *olt_gmtime_r(const long long *, void *), *olt_localtime_r(const long long *, void *);
extern void *olt___stdoutp;
void ol_libc_set_log_sink(void (*)(void *, const char *, size_t), void *); void ol_libc_set_clock_ms(uint64_t (*)(void *), void *);
size_t ol_libc_arena_stats(size_t *, size_t *);

static int pass, fail, checks; static const char *cur;
#define CHECK(c) do { checks++; if (!(c)) { fail++; printf("  FAIL[%s] %s:%d %s\n", cur, __FILE__, __LINE__, #c); } } while (0)
#define CASE(n) do { cur = n; pass++; int f0 = fail; (void)f0; } while (0)
static double ulps(double a, double b) { if (a == b) return 0; if (isnan(a) && isnan(b)) return 0; if (isinf(a) || isinf(b) || isnan(a) || isnan(b)) return 1e30; double s = nextafter(b, INFINITY) - b; double sm = fabs(b) < 2.2250738585072014e-308 ? 4.9e-324 : s; return fabs(a - b) / sm; }
static uint64_t rng = 88172645463325252ull; static uint64_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
static double rfrac(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double maxu[40]; static const char *maxn[40]; static int nmax;
static void sweep(const char *name, double (*a)(double), double (*r)(double), double lo, double hi, int n, double tol, int logscale)
{
    double mx = 0, worst = 0;
    for (int i = 0; i < n; i++) {
        double x = logscale ? lo * pow(hi / lo, rfrac()) : lo + (hi - lo) * rfrac();
        double u = ulps(a(x), r(x)); if (u > mx) { mx = u; worst = x; }
    }
    printf("  %-8s max %.2f ulp (x=%g, %d samples)\n", name, mx, worst, n);
    maxn[nmax] = name; maxu[nmax++] = mx; cur = name; CHECK(mx <= tol);
}
static char sink[4096]; static size_t sinkn;
static void sink_fn(void *ud, const char *p, size_t n) { (void)ud; if (sinkn + n < sizeof sink) { memcpy(sink + sinkn, p, n); sinkn += n; sink[sinkn] = 0; } }
static uint64_t clk = 0; static uint64_t clk_fn(void *ud) { (void)ud; return clk; }
static char B[512];
#define FMT(exp, ...) do { olt_snprintf(B, sizeof B, __VA_ARGS__); checks++; if (strcmp(B, exp)) { fail++; printf("  FAIL[%s] fmt %s: got '%s' want '%s'\n", cur, #__VA_ARGS__, B, exp); } } while (0)
#define FMTREF(...) do { char R[512]; snprintf(R, sizeof R, __VA_ARGS__); olt_snprintf(B, sizeof B, __VA_ARGS__); checks++; if (strcmp(B, R)) { fail++; printf("  FAIL[%s] fmt %s: got '%s' want '%s'\n", cur, #__VA_ARGS__, B, R); } } while (0)
static void d(double x) { (void)x; }
static void *ptrs[2000]; static size_t psz[2000];
static int jbuf_ok; static long long jb[16] __attribute__((aligned(16)));
__attribute__((noinline)) static void thrower(int depth, int v) { volatile char pad[64]; pad[0] = (char)depth; if (depth) thrower(depth - 1, v); else olt_longjmp(jb, v); }
int main(void)
{
    ol_libc_set_log_sink(sink_fn, 0); ol_libc_set_clock_ms(clk_fn, 0);
    CASE("sin/cos/tan"); sweep("sin", olt_sin, REF_sin, -10, 10, 20000, 2, 0); sweep("cos", olt_cos, REF_cos, -10, 10, 20000, 2, 0); sweep("tan", olt_tan, REF_tan, -1.5, 1.5, 20000, 3, 0);
    CASE("sin/cos big"); sweep("sinbig", olt_sin, REF_sin, -1e6, 1e6, 5000, 4, 0); sweep("cosbig", olt_cos, REF_cos, -1e8, 1e8, 5000, 4, 0);
    CASE("sin exact"); CHECK(olt_sin(0) == 0); CHECK(signbit(olt_sin(-0.0))); CHECK(olt_cos(0) == 1); CHECK(isnan(olt_sin(INFINITY))); CHECK(isnan(olt_cos(NAN)));
    CASE("asin/acos/atan"); sweep("asin", olt_asin, REF_asin, -1, 1, 20000, 3, 0); sweep("acos", olt_acos, REF_acos, -1, 1, 20000, 3, 0); sweep("atan", olt_atan, REF_atan, -50, 50, 20000, 2, 0); sweep("atanbig", olt_atan, REF_atan, 1e3, 1e300, 5000, 2, 1);
    CASE("asin domain"); CHECK(isnan(olt_asin(1.5))); CHECK(olt_acos(1) == 0); CHECK(olt_asin(1) == REF_asin(1)); CHECK(olt_acos(-1) == REF_acos(-1));
    CASE("atan2"); { double mx = 0; for (int i = 0; i < 20000; i++) { double y = (rfrac() - .5) * 200, x = (rfrac() - .5) * 200; double u = ulps(olt_atan2(y, x), REF_atan2(y, x)); if (u > mx) mx = u; } printf("  atan2    max %.2f ulp\n", mx); CHECK(mx <= 3); }
    CASE("atan2 special"); CHECK(olt_atan2(0, -1) == REF_atan2(0, -1)); CHECK(olt_atan2(-0.0, -1) == REF_atan2(-0.0, -1)); CHECK(olt_atan2(1, 0) == REF_atan2(1, 0)); CHECK(olt_atan2(INFINITY, -INFINITY) == REF_atan2(INFINITY, -INFINITY)); CHECK(olt_atan2(1, INFINITY) == 0);
    CASE("sinh/cosh/tanh"); sweep("sinh", olt_sinh, REF_sinh, -20, 20, 20000, 3, 0); sweep("cosh", olt_cosh, REF_cosh, -20, 20, 20000, 3, 0); sweep("tanh", olt_tanh, REF_tanh, -10, 10, 20000, 3, 0); sweep("sinh_s", olt_sinh, REF_sinh, 1e-8, 0.5, 5000, 3, 1);
    CASE("hyp limits"); CHECK(olt_tanh(40) == 1); CHECK(olt_tanh(-40) == -1); CHECK(isinf(olt_cosh(900))); CHECK(olt_sinh(-900) < -1e300);
    CASE("exp"); sweep("exp", olt_exp, REF_exp, -700, 700, 20000, 2, 0); sweep("exp_s", olt_exp, REF_exp, -1, 1, 20000, 2, 0); CHECK(olt_exp(0) == 1); CHECK(isinf(olt_exp(800))); CHECK(olt_exp(-800) == 0); CHECK(isnan(olt_exp(NAN)));
    CASE("log"); sweep("log", olt_log, REF_log, 1e-300, 1e300, 20000, 2, 1); sweep("log_1", olt_log, REF_log, 0.5, 2, 20000, 4, 0); CHECK(olt_log(1) == 0); CHECK(isinf(olt_log(0)) && olt_log(0) < 0); CHECK(isnan(olt_log(-1)));
    CASE("log2/log10"); sweep("log2", olt_log2, REF_log2, 1e-300, 1e300, 20000, 2, 1); sweep("log10", olt_log10, REF_log10, 1e-300, 1e300, 20000, 2, 1); CHECK(olt_log2(1024) == 10); CHECK(olt_log2(0.125) == -3); CHECK(olt_log10(1000) == 3); CHECK(olt_log10(1e-5) == -5);
    CASE("pow"); { double mx = 0, w = 0; for (int i = 0; i < 20000; i++) { double x = 0.01 + rfrac() * 100, y = (rfrac() - .5) * 20; double u = ulps(olt_pow(x, y), pow(x, y)); if (u > mx) { mx = u; w = x; } } printf("  pow      max %.2f ulp (x=%g)\n", mx, w); CHECK(mx <= 4); }
    CASE("pow exact"); CHECK(olt_pow(2, 10) == 1024); CHECK(olt_pow(-2, 3) == -8); CHECK(olt_pow(10, -2) == pow(10, -2)); CHECK(olt_pow(3, 0.5) == pow(3, .5) || ulps(olt_pow(3, .5), pow(3, .5)) <= 1); CHECK(olt_pow(2, 0.5) > 1.41421356 && olt_pow(2, .5) < 1.41421357);
    CASE("pow special"); CHECK(olt_pow(0, 0) == 1); CHECK(isnan(olt_pow(-8, 1. / 3))); CHECK(isinf(olt_pow(0, -1))); CHECK(olt_pow(1, NAN) == 1); CHECK(olt_pow(-1, INFINITY) == 1); CHECK(olt_pow(0.5, INFINITY) == 0); CHECK(isinf(olt_pow(2, 2000))); CHECK(olt_pow(2, -2000) == 0);
    CASE("fmod/frexp/ldexp/modf"); { int bad = 0; for (int i = 0; i < 20000; i++) { double x = (rfrac() - .5) * 1e6, y = (rfrac() - .5) * 1e3; if (olt_fmod(x, y) != REF_fmod(x, y)) bad++; int e1, e2; double m1 = olt_frexp(x, &e1), m2 = frexp(x, &e2); if (m1 != m2 || e1 != e2) bad++; int k = (int)(rnd() % 200) - 100; if (olt_ldexp(x, k) != ldexp(x, k)) bad++; double i1, i2; double f1 = olt_modf(x, &i1), f2 = modf(x, &i2); if (f1 != f2 || i1 != i2) bad++; } CHECK(bad == 0); }
    CASE("ldexp subnormal"); CHECK(olt_ldexp(1, -1074) == 4.9406564584124654e-324); CHECK(olt_ldexp(1, -1080) == 0); CHECK(isinf(olt_ldexp(1, 1024))); { int e; CHECK(olt_frexp(4.9406564584124654e-324, &e) == 0.5 && e == -1073); } CHECK(olt_fmod(-5.5, 2) == -1.5); CHECK(isnan(olt_fmod(1, 0)));
    CASE("printf int"); FMT("42", "%d", 42); FMT("-7", "%i", -7); FMT("4294967295", "%u", 4294967295u); FMT("ff", "%x", 255); FMT("FF", "%X", 255); FMT("  12", "%4d", 12); FMT("12  |", "%-4d|", 12); FMT("0012", "%04d", 12); FMT("+5", "%+d", 5); FMT("-9223372036854775808", "%lld", (long long)INT64_MIN); FMT("18446744073709551615", "%llu", ~0ull); FMT("0x1f", "%#x", 31); FMT("00042", "%.5d", 42); FMT("123456789012", "%ld", 123456789012L);
    CASE("printf str/char"); FMT("abc", "%s", "abc"); FMT("ab", "%.2s", "abc"); FMT("  abc", "%5s", "abc"); FMT("(null)", "%s", (char *)0); FMT("x", "%c", 'x'); FMT("100%", "%d%%", 100); FMT("5 b", "%d %s", 5, "b");
    CASE("printf %g luau"); FMT("0.1", "%.14g", 0.1); FMT("1e+15", "%.14g", 1e15); FMT("123456789012", "%.14g", 123456789012.0); FMT("3.1415926535898", "%.14g", 3.14159265358979); FMT("-0", "%.14g", -0.0); FMT("1e-05", "%.14g", 1e-5); FMT("0.0001", "%.14g", 1e-4); FMT("100000", "%g", 1e5); FMT("1e+06", "%g", 1e6); FMT("inf", "%g", INFINITY); FMT("-inf", "%.14g", -INFINITY); FMT("2.5", "%g", 2.5);
    CASE("printf %g vs libc"); { double v[] = {1.0 / 3, 2.0 / 3, 123.456, 1e-10, 9.9999999999999e14, 99999.5, 5e-324, 1.7976931348623157e308, 0.30000000000000004, 1234567.0, 0.5, 100, 1e21, 255.0 / 7}; for (unsigned i = 0; i < sizeof v / sizeof *v; i++) { FMTREF("%.14g", v[i]); FMTREF("%g", v[i]); FMTREF("%.3g", v[i]); FMTREF("%.10e", v[i]); } }
    CASE("printf %f"); FMT("3.141593", "%f", 3.14159265358979); FMT("0.50", "%.2f", 0.5); FMT("-2.5", "%.1f", -2.5); FMT("1000000.000000", "%f", 1e6); FMT("0.000000", "%f", 1e-9); FMT("1", "%.0f", 0.9); FMT("  1.50", "%6.2f", 1.5); FMT("001.50", "%06.2f", 1.5); { double v[] = {0.1, 123.456789, 99.999, 0.0005, 1e10, 12345678.9, 0.999999, 2.675}; for (unsigned i = 0; i < sizeof v / sizeof *v; i++) { FMTREF("%f", v[i]); FMTREF("%.2f", v[i]); FMTREF("%.0f", v[i]); FMTREF("%8.3f", v[i]); } }
    CASE("snprintf trunc"); { char b[8]; int r = olt_snprintf(b, 4, "%s", "abcdefgh"); CHECK(r == 8 && !strcmp(b, "abc")); CHECK(olt_snprintf(0, 0, "%d", 12345) == 5); r = olt_snprintf(b, 0, "x"); CHECK(r == 1); }
    CASE("vsnprintf"); { char b[64]; extern int vwrap(char *, size_t, const char *, ...); vwrap(b, sizeof b, "%d-%s-%.1f", 3, "x", 1.25); CHECK(!strcmp(b, "3-x-1.2") || !strcmp(b, "3-x-1.3")); }
    CASE("fwrite/fputc/fprintf sink"); sinkn = 0; CHECK(olt_fwrite("hello", 1, 5, olt___stdoutp) == 5); olt_fputc('!', olt___stdoutp); olt_fprintf(olt___stdoutp, " %d|%s", 7, "z"); CHECK(!strcmp(sink, "hello! 7|z")); { char big[800]; memset(big, 'a', 799); big[799] = 0; sinkn = 0; CHECK(olt_fprintf(olt___stdoutp, "%s", big) == 799 && sinkn == 799); }
    CASE("strtod"); { const char *c[] = {"0", "1", "-1.5", "3.14159", "1e10", "1E-5", ".5", "5.", "  42abc", "0.1", "123456789012345678901234567890", "1.7976931348623157e308", "2.2250738585072014e-308", "4.9e-324", "1e400", "1e-400", "0x1p4", "0x1.8p1", "-0", "+7", "9007199254740993", "0.30000000000000004", "123.456e2", "1e", "abc", "-", "1.5e+3x"}; for (unsigned i = 0; i < sizeof c / sizeof *c; i++) { char *e1, *e2; double a = olt_strtod(c[i], &e1), b = strtod(c[i], &e2); checks++; if (e1 != c[i] + (e2 - c[i]) || ulps(a, b) > 1 || signbit(a) != signbit(b)) { fail++; printf("  FAIL[strtod] '%s' got %.17g want %.17g end %ld/%ld\n", c[i], a, b, (long)(e1 - c[i]), (long)(e2 - c[i])); } } }
    CASE("strtod special"); { char *e; CHECK(isinf(olt_strtod("inf", &e)) && *e == 0); CHECK(isinf(olt_strtod("-Infinity", &e)) && *e == 0); CHECK(isnan(olt_strtod("nan", &e))); CHECK(olt_strtod("x", &e) == 0); }
    CASE("strtod roundtrip"); { int bad = 0; for (int i = 0; i < 5000; i++) { double v = (rfrac() - .5) * pow(10, (int)(rnd() % 40) - 20); char t[64]; snprintf(t, sizeof t, "%.17g", v); if (ulps(olt_strtod(t, 0), v) > 1) bad++; olt_snprintf(B, sizeof B, "%.17g", v); if (ulps(strtod(B, 0), v) > 1) bad++; } CHECK(bad == 0); }
    CASE("strtoul/ull"); { char *e; CHECK(olt_strtoul("123", &e, 10) == 123 && !*e); CHECK(olt_strtoul("0xff", &e, 0) == 255); CHECK(olt_strtoul("ff", &e, 16) == 255); CHECK(olt_strtoul("0755", &e, 0) == 0755); CHECK(olt_strtoul("z", &e, 36) == 35); CHECK(olt_strtoull("18446744073709551615", &e, 10) == ~0ull); CHECK(olt_strtoull("18446744073709551616", &e, 10) == ~0ull); CHECK(olt_strtoul("-1", &e, 10) == (unsigned long)-1); CHECK(olt_strtoul("  12x", &e, 10) == 12 && *e == 'x'); CHECK(olt_strtoul("x", &e, 10) == 0); CHECK(olt_strtoull("0x", &e, 16) == 0 && *e == 'x'); }
    CASE("malloc basic"); { void *a = olt_malloc(10), *b = olt_malloc(100); CHECK(a && b && a != b); CHECK(((uintptr_t)a & 15) == 0 && ((uintptr_t)b & 15) == 0); memset(a, 1, 10); memset(b, 2, 100); olt_free(a); olt_free(b); olt_free(0); void *c = olt_malloc(0); CHECK(c); olt_free(c); void *z = olt_calloc(10, 8); CHECK(z && !((char *)z)[79]); olt_free(z); CHECK(!olt_calloc((size_t)-1, 4)); }
    CASE("malloc oom"); { size_t cur0; ol_libc_arena_stats(&cur0, 0); CHECK(!olt_malloc(1 << 30)); void *a = olt_malloc(200000); CHECK(a); CHECK(!olt_malloc(100000)); olt_free(a); void *b = olt_malloc(250000); CHECK(b); olt_free(b); size_t cur1; ol_libc_arena_stats(&cur1, 0); CHECK(cur1 == cur0); }
    CASE("realloc"); { unsigned char *p = olt_malloc(32); for (int i = 0; i < 32; i++) p[i] = (unsigned char)i; p = olt_realloc(p, 4096); CHECK(p); for (int i = 0; i < 32; i++) CHECK(p[i] == i); p = olt_realloc(p, 16); for (int i = 0; i < 16; i++) CHECK(p[i] == i); CHECK(olt_realloc(p, 0) == 0); void *q = olt_realloc(0, 50); CHECK(q); olt_free(q); }
    CASE("malloc stress"); { size_t cur0; ol_libc_arena_stats(&cur0, 0); for (int it = 0; it < 200000; it++) { int i = (int)(rnd() % 2000); if (ptrs[i]) { unsigned char *p = ptrs[i]; for (size_t k = 0; k < psz[i]; k += 17) if (p[k] != (unsigned char)(i + k)) { fail++; printf("  corrupt %d\n", i); break; } if (rnd() % 3 == 0) { size_t n = rnd() % 600 + 1; void *q = olt_realloc(p, n); if (q) { size_t keep = n < psz[i] ? n : psz[i]; for (size_t k = 0; k < keep; k += 17) if (((unsigned char *)q)[k] != (unsigned char)(i + k)) { fail++; printf("  realloc corrupt\n"); break; } ptrs[i] = q; psz[i] = n; for (size_t k = 0; k < n; k += 1) ((unsigned char *)q)[k] = (unsigned char)(i + k); } } else { olt_free(p); ptrs[i] = 0; } } else { size_t n = rnd() % 1500 + 1; unsigned char *p = olt_malloc(n); if (p) { if (((uintptr_t)p & 15)) fail++; ptrs[i] = p; psz[i] = n; for (size_t k = 0; k < n; k++) p[k] = (unsigned char)(i + k); } } } checks++; for (int i = 0; i < 2000; i++) if (ptrs[i]) { olt_free(ptrs[i]); ptrs[i] = 0; } size_t cur1, pk; ol_libc_arena_stats(&cur1, &pk); printf("  stress: live-end ok, peak %zu of arena\n", pk); CHECK(cur1 == cur0); void *all = olt_malloc(250000); CHECK(all); olt_free(all); }
    CASE("setjmp/longjmp"); { volatile int n = 0; int r = olt_setjmp(jb); if (r == 0) { n++; thrower(50, 7); CHECK(0); } else { CHECK(r == 7); CHECK(n == 1); } r = olt_setjmp(jb); if (!r) thrower(0, 0); else CHECK(r == 1); }
    CASE("setjmp reentrant loop"); { volatile int sum = 0; for (int i = 0; i < 1000; i++) { int r = olt_setjmp(jb); if (!r) thrower(i % 5, i + 1); else sum += r; } CHECK(sum == 500500); }
    CASE("mem*"); { char a[32], b[32]; olt_memset(a, 'x', 32); CHECK(a[0] == 'x' && a[31] == 'x'); olt_memcpy(b, a, 32); CHECK(!olt_memcmp(a, b, 32)); b[10] = 'y'; CHECK(olt_memcmp(a, b, 32) < 0 && olt_memcmp(b, a, 32) > 0); char m[16] = "0123456789abcde"; olt_memmove(m + 2, m, 10); CHECK(!memcmp(m, "0101234567", 10 + 0) || !memcmp(m, "0101234567", 10)); olt_memmove(m, m + 2, 8); CHECK(!memcmp(m, "01234567", 8));  const char *s = "abcdef"; CHECK(olt_memchr(s, 'd', 6) == s + 3); CHECK(!olt_memchr(s, 'd', 3)); CHECK(olt_memcmp(s, s, 0) == 0); }
    CASE("str*"); { CHECK(olt_strlen("hello") == 5 && olt_strlen("") == 0); const char *s = "hello"; CHECK(olt_strchr(s, 'l') == s + 2 && olt_strchr(s, 0) == s + 5 && !olt_strchr(s, 'z')); CHECK(olt_strcmp("a", "b") < 0 && olt_strcmp("b", "a") > 0 && !olt_strcmp("a", "a") && olt_strcmp("a", "ab") < 0); char b[32] = "ab"; olt_strcat(b, "cd"); CHECK(!strcmp(b, "abcd")); olt_strncat(b, "efgh", 2); CHECK(!strcmp(b, "abcdef")); char c[8]; olt_strncpy(c, "xy", 8); CHECK(!strcmp(c, "xy") && c[7] == 0); olt_strncpy(c, "123456789", 4); CHECK(!memcmp(c, "1234", 4)); CHECK(olt_strcspn("abc,def", ",;") == 3 && olt_strcspn("abc", "z") == 3); CHECK(olt_strpbrk("hello", "lo") == s + 2 && !olt_strpbrk("hello", "xyz")); }
    CASE("ctype"); { int bad = 0; for (int c = -1; c < 256; c++) { if (c < 0 || c > 127) { if (c >= 0 && (olt_isalpha(c) || olt_isspace(c) || olt_isprint_dummy(c))) bad++; continue; } if (!!olt_isalnum(c) != !!isalnum(c) || !!olt_isalpha(c) != !!isalpha(c) || !!olt_iscntrl(c) != !!iscntrl(c) || !!olt_isgraph(c) != !!isgraph(c) || !!olt_islower(c) != !!islower(c) || !!olt_ispunct(c) != !!ispunct(c) || !!olt_isspace(c) != !!isspace(c) || !!olt_isupper(c) != !!isupper(c) || !!olt_isxdigit(c) != !!isxdigit(c) || olt_tolower(c) != tolower(c) || olt_toupper(c) != toupper(c)) bad++; } CHECK(bad == 0); }
    CASE("time"); { clk = 0; CHECK(olt_time(0) == 0 && olt_clock() == 0); clk = 86400000ull * 365 + 3723004; long long t; CHECK(olt_time(&t) == 86400ll * 365 + 3723 && t == 86400ll * 365 + 3723); CHECK(olt_clock() == (int)(clk * 128 / 1000)); struct { long long s, n; } ts; CHECK(olt_clock_gettime(1, &ts) == 0 && ts.s == t && ts.n == 4000000); CHECK(olt_difftime(10, 4) == 6.0); }
    CASE("gmtime/strftime"); { long long tv[] = {0, 951782400LL, 1700000000LL, 4102444799LL, -86400LL, 1234567890LL, 1709164800LL}; for (unsigned i = 0; i < sizeof tv / sizeof *tv; i++) { struct tm ref; time_t tt = (time_t)tv[i]; gmtime_r(&tt, &ref); struct { int a[9]; long g; const char *z; } mine; olt_gmtime_r(&tv[i], &mine); CHECK(!memcmp(mine.a, &ref, 9 * sizeof(int))); char b1[128], b2[128]; olt_strftime(b1, sizeof b1, "%Y-%m-%d %H:%M:%S %j %a %b %p %y", &mine); strftime(b2, sizeof b2, "%Y-%m-%d %H:%M:%S %j %a %b %p %y", &ref); CHECK(!strcmp(b1, b2)); } char sm[5]; struct { int a[9]; long g; const char *z; } z0 = {{1, 2, 3, 4, 5, 6, 0, 0, 0}, 0, 0}; CHECK(olt_strftime(sm, 5, "%Y-%m", &z0) == 0); CHECK(olt_strftime(sm, 8, "%H", &z0) == 2); }
    printf("cases=%d checks=%d fail=%d\n", pass, checks, fail);
    return fail != 0;
}
int olt_isprint_dummy(int c) { (void)c; return 0; }
int vwrap(char *b, size_t n, const char *f, ...) { va_list ap; va_start(ap, f); int r = olt_vsnprintf(b, n, f, ap); va_end(ap); return r; }
