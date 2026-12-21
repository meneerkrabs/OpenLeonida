/* ol_freestanding_luau_libc.c -- minimale libc voor de VM-only Luau in het OpenLeonida-menu (C11, freestanding).
 * Levert de 65 onopgeloste imports van de VM plus calloc/strncmp/strcpy/strrchr/strstr/bcmp.
 * Doel: x86-64 (PS5). Alleen stddef/stdint/stdarg/limits; geen libc-headers.
 *
 * Configuratie (compile-time):  -DOL_LIBC_ARENA_SIZE=<bytes> (noodpoot, standaard 64 KiB, statisch in .bss)
 *   -DOL_LIBC_NO_MEM  : laat memset/memcpy/memcmp weg (het menu levert ze in runtime.c)
 * Arena: de loader alloceert de Luau/libc-heap in het spelproces (eigen dbg_alloc) en zet pointer+grootte in het
 * CTRL-page (OL_CTRL_HEAP/OL_CTRL_HEAP_SIZE, zie LeonidaMenu/src/types.h). vise_glue geeft ze door via
 * ol_libc_set_arena() vóór de eerste alloc; zonder geldige injectie (hosttests) geldt de statische noodpoot.
 * Runtime-injectie: ol_libc_set_log_sink(), ol_libc_set_clock_ms().
 * Math: berekend in 80-bit long double (x87) en afgerond naar double; maximale fout, zie MATH_NOTES hieronder.
 * Geen errno, geen locale (C-locale, ASCII), geen draden.
 *
 * MATH_NOTES (gemeten in tests/test_libc.c tegen libm, zie logs/):
 *   exp/log/log2/log10/sin/cos/tan/atan/atan2/asin/acos/sinh/cosh/tanh/pow: <= ~1 ulp (doel: 2e-16 relatief);
 *   sin/cos/tan: Cody-Waite 4-delige pi/2 voor |x| <= 1e9; daarboven absolute fout ~ |x|*5e-20 (geen Payne-Hanek).
 *   fmod/frexp/ldexp/modf: exact.  pow: exacte gehele machten (|y|<=64) via herhaald vermenigvuldigen.
 *   printf-%g/%e/%f: 18 significante cijfers max (daarna nullen); correct afgerond tot ~17 cijfers (long double). */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <limits.h>

#ifdef OL_TEST_RENAME
#include "ol_rename.h"
#endif
#ifndef OL_LIBC_ARENA_SIZE
#define OL_LIBC_ARENA_SIZE (16u * 1024u)                /* statische noodpoot (was 64 KiB; loader levert 1 MiB) */
#endif
#define OLX __attribute__((visibility("default")))

typedef long double ld;
typedef unsigned long long ull;

/* ---------------------------------------------------------------- injectie */
typedef void (*ol_log_sink_fn)(void *ud, const char *p, size_t n);
typedef uint64_t (*ol_clock_ms_fn)(void *ud);
static ol_log_sink_fn g_sink; static void *g_sink_ud;
static ol_clock_ms_fn g_clk; static void *g_clk_ud;
void ol_libc_set_log_sink(ol_log_sink_fn f, void *ud) { g_sink = f; g_sink_ud = ud; }
void ol_libc_set_clock_ms(ol_clock_ms_fn f, void *ud) { g_clk = f; g_clk_ud = ud; }
static uint64_t now_ms(void) { return g_clk ? g_clk(g_clk_ud) : 0; }

/* ------------------------------------------------------------------ mem* */
#ifdef OL_LIBC_NO_MEM
void *memset(void *, int, size_t); void *memcpy(void *, const void *, size_t); int memcmp(const void *, const void *, size_t);
#else
void *memset(void *d, int v, size_t n) { unsigned char *p = d; for (size_t i = 0; i < n; i++) p[i] = (unsigned char)v; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; for (size_t i = 0; i < n; i++) a[i] = b[i]; return d; }
int memcmp(const void *a, const void *b, size_t n) { const unsigned char *x = a, *y = b; for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1; return 0; }
#endif
int bcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst; const unsigned char *s = src;
    if ((uintptr_t)d < (uintptr_t)s) { for (size_t i = 0; i < n; ++i) d[i] = s[i]; }
    else { while (n) { --n; d[n] = s[n]; } }
    return dst;
}
void *memchr(const void *p, int c, size_t n) { const unsigned char *s = p; for (size_t i = 0; i < n; i++) if (s[i] == (unsigned char)c) return (void *)(s + i); return NULL; }

/* ------------------------------------------------------------------ str* */
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return NULL; } }
char *strrchr(const char *s, int c) { const char *r = NULL; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { while (n && *a && *a == *b) { a++; b++; n--; } return n ? (unsigned char)*a - (unsigned char)*b : 0; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) {} return r; }
size_t strcspn(const char *s, const char *rej) { size_t n = 0; for (; s[n]; n++) if (strchr(rej, s[n])) break; return n; }
char *strpbrk(const char *s, const char *acc) { for (; *s; s++) if (strchr(acc, *s)) return (char *)s; return NULL; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
char *strncat(char *d, const char *s, size_t n) { char *e = d + strlen(d); size_t i = 0; for (; i < n && s[i]; i++) e[i] = s[i]; e[i] = 0; return d; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *strstr(const char *h, const char *nd) { size_t n = strlen(nd); if (!n) return (char *)h; for (; *h; h++) if (*h == *nd && !strncmp(h, nd, n)) return (char *)h; return NULL; }

/* ----------------------------------------------------------------- ctype */
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || (c >= '0' && c <= '9'); }
int isxdigit(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
int isgraph(int c) { return c > 32 && c < 127; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int tolower(int c) { return isupper(c) ? c + 32 : c; }
int toupper(int c) { return islower(c) ? c - 32 : c; }

/* ----------------------------------------------------------------- abort */
void abort(void) { for (;;) __asm__ volatile("ud2"); }

/* --------------------------------------------------------------- malloc
 * Eerste-pasvorm over één arena. Blok = 16-byte header {size, used} + payload (16-uitgelijnd).
 * Aaneengesloten vrije blokken worden bij alloc/free samengevoegd. Geen thread-safety.
 * De arena zelf is niet statisch: de loader alloceert de heap als eigen dbg_alloc in het spelproces en
 * publiceert pointer+grootte in het CTRL-page; vise_glue roept ol_libc_set_arena() aan vóór de eerste
 * Luau-allocatie. Zonder injectie (hosttests) geldt de kleine statische noodpoot, zodat de menu-image
 * geen 2 MiB .bss meer draagt. */
typedef struct blk { size_t size; size_t used; } blk;   /* size = payload-bytes (veelvoud van 16) */
#ifndef OL_LIBC_ARENA_MIN
#define OL_LIBC_ARENA_MIN (64u * 1024u)
#endif
#ifndef OL_LIBC_ARENA_MAX
#define OL_LIBC_ARENA_MAX (64u * 1024u * 1024u)
#endif
static unsigned char g_fallback[OL_LIBC_ARENA_SIZE] __attribute__((aligned(16)));
static unsigned char *g_arena;
static size_t g_arena_size;
static int g_arena_init;
static size_t g_peak, g_cur;
#define HDR sizeof(blk)
static blk *nextb(blk *b) { unsigned char *n = (unsigned char *)b + HDR + b->size; return n >= g_arena + g_arena_size ? NULL : (blk *)n; }
static void arena_init(void) { if (!g_arena) { g_arena = g_fallback; g_arena_size = sizeof g_fallback; } blk *b = (blk *)g_arena; b->size = g_arena_size - HDR; b->used = 0; g_arena_init = 1; }
static void merge(blk *b) { blk *n; while (!b->used && (n = nextb(b)) && !n->used) b->size += HDR + n->size; }
/* Injectie vanuit de menu (vise_glue): pointer en grootte uit het CTRL-page. Ongeldige waarden (null, niet
 * 16-uitgelijnd, te klein of absurd groot) laten de noodpoot staan. Na de eerste allocatie ligt de keuze vast;
 * geeft 1 terug als de arena is overgenomen. */
int ol_libc_set_arena(void *p, size_t n)
{
    if (p && ((uintptr_t)p & 15)) return 0;
    if (n < OL_LIBC_ARENA_MIN || n > OL_LIBC_ARENA_MAX) return 0;
    n &= ~(size_t)15;
    if (!p) return 0;
    if (g_arena_init) {
        /* De noodpoot is al gebruikt (menu draaide al vóór VISE_GO): mag alleen plaatsmaken
         * zolang er geen levende blokken zijn en de huidige arena de statische fallback is. */
        if (g_arena != g_fallback || g_cur != 0) return 0;
        g_arena_init = 0;
    }
    g_arena = (unsigned char *)p; g_arena_size = n;
    arena_init();
    return 1;
}
void *malloc(size_t n)
{
    if (!g_arena_init) arena_init();
    if (!n) n = 1;
    if (n > g_arena_size) return NULL;
    n = (n + 15) & ~(size_t)15;
    for (blk *b = (blk *)g_arena; b; b = nextb(b)) {
        if (b->used) continue;
        merge(b);
        if (b->size < n) continue;
        if (b->size >= n + HDR + 16) { blk *r = (blk *)((unsigned char *)b + HDR + n); r->size = b->size - n - HDR; r->used = 0; b->size = n; }
        b->used = 1; g_cur += b->size; if (g_cur > g_peak) g_peak = g_cur;
        return (unsigned char *)b + HDR;
    }
    return NULL;
}
void free(void *p)
{
    if (!p) return;
    blk *b = (blk *)((unsigned char *)p - HDR);
    if (!b->used) return;
    b->used = 0; g_cur -= b->size; merge(b);
}
void *calloc(size_t a, size_t b)
{
    if (a && b > (size_t)-1 / a) return NULL;
    size_t n = a * b; void *p = malloc(n); if (p) memset(p, 0, n); return p;
}
void *realloc(void *p, size_t n)
{
    if (!p) return malloc(n);
    if (!n) { free(p); return NULL; }
    blk *b = (blk *)((unsigned char *)p - HDR);
    size_t want = (n + 15) & ~(size_t)15;
    if (want < n) return NULL;
    size_t old = b->size;
    blk *nx = nextb(b);
    while (nx && !nx->used && b->size < want) { b->size += HDR + nx->size; nx = nextb(b); } /* in-place groei */
    if (b->size >= want) {
        if (b->size >= want + HDR + 16) { blk *r = (blk *)((unsigned char *)b + HDR + want); r->size = b->size - want - HDR; r->used = 0; b->size = want; merge(r); }
        g_cur += b->size - old; if (g_cur > g_peak) g_peak = g_cur;
        return p;
    }
    void *q = malloc(n);
    if (!q) { g_cur += b->size - old; return NULL; } /* b is al samengevoegd maar nog 'used': geldig */
    g_cur += b->size - old;
    memcpy(q, p, old < n ? old : n); free(p);
    return q;
}
/* diagnostiek: bytes in gebruik / piek / arena-grootte */
size_t ol_libc_arena_stats(size_t *cur, size_t *peak) { if (cur) *cur = g_cur; if (peak) *peak = g_peak; return g_arena ? g_arena_size : sizeof g_fallback; }

/* --------------------------------------------------------- setjmp/longjmp
 * buf (>= 64 bytes): rbx rbp r12 r13 r14 r15 rsp(na return) rip.  Alleen x86-64 SysV. */
__attribute__((naked)) int setjmp(void *env)
{
    __asm__ volatile(
        "movq %rbx, 0(%rdi)\n movq %rbp, 8(%rdi)\n movq %r12, 16(%rdi)\n movq %r13, 24(%rdi)\n"
        "movq %r14, 32(%rdi)\n movq %r15, 40(%rdi)\n leaq 8(%rsp), %rdx\n movq %rdx, 48(%rdi)\n"
        "movq (%rsp), %rdx\n movq %rdx, 56(%rdi)\n xorl %eax, %eax\n ret\n");
}
__attribute__((naked, noreturn)) void longjmp(void *env, int val)
{
    __asm__ volatile(
        "movl %esi, %eax\n testl %eax, %eax\n jnz 1f\n incl %eax\n1:\n"
        "movq 0(%rdi), %rbx\n movq 8(%rdi), %rbp\n movq 16(%rdi), %r12\n movq 24(%rdi), %r13\n"
        "movq 32(%rdi), %r14\n movq 40(%rdi), %r15\n movq 48(%rdi), %rsp\n jmp *56(%rdi)\n");
}

/* ------------------------------------------------------------------ math */
static inline uint64_t d2u(double d) { union { double d; uint64_t u; } c = {d}; return c.u; }
static inline double u2d(uint64_t u) { union { double d; uint64_t u; } c; c.u = u; return c.d; }
static double D_NAN(void) { return u2d(0x7ff8000000000000ull); }
static double D_INF(void) { return u2d(0x7ff0000000000000ull); }
static int d_isnan(double d) { return (d2u(d) & 0x7fffffffffffffffull) > 0x7ff0000000000000ull; }
static int d_isinf(double d) { return (d2u(d) & 0x7fffffffffffffffull) == 0x7ff0000000000000ull; }
static int d_neg(double d) { return (int)(d2u(d) >> 63); }
static double d_abs(double d) { return u2d(d2u(d) & 0x7fffffffffffffffull); }
static ld l_sqrt(ld x) { __asm__("fsqrt" : "+t"(x)); return x; }
static ld l_rint(ld x) { __asm__("frndint" : "+t"(x)); return x; }
static ld l_pow2(int k) { /* 2^k, k in [-16382, 16383] */
    union { ld l; struct { uint64_t m; uint16_t se; } p; } c; c.p.m = 0x8000000000000000ull; c.p.se = (uint16_t)(k + 16383); return c.l; }
static ld l_pow10(int n)
{
    ld r = 1, b = 10; unsigned e = n < 0 ? (unsigned)-n : (unsigned)n;
    while (e) { if (e & 1) r *= b; b *= b; e >>= 1; }
    return n < 0 ? 1 / r : r;
}

double frexp(double x, int *e)
{
    *e = 0;
    if (x == 0 || d_isnan(x) || d_isinf(x)) return x;
    uint64_t u = d2u(x); int ex = (int)((u >> 52) & 0x7ff);
    if (!ex) { x *= 0x1p54; u = d2u(x); ex = (int)((u >> 52) & 0x7ff); *e = -54; }
    *e += ex - 1022;
    return u2d((u & 0x800fffffffffffffull) | (1022ull << 52));
}
double ldexp(double x, int n)
{
    if (x == 0 || d_isnan(x) || d_isinf(x)) return x;
    if (n > 3000) n = 3000; else if (n < -3000) n = -3000;
    ld r = (ld)x;
    int rest = n;
    while (rest > 1000) { r *= 0x1p1000L; rest -= 1000; }
    while (rest < -1000) { r *= 0x1p-1000L; rest += 1000; }
    if (rest) r *= l_pow2(rest);
    return (double)r;  /* een enkele afronding: ook subnormaal correct */
}
double modf(double x, double *ip)
{
    if (d_isinf(x)) { *ip = x; return u2d(d2u(x) & 0x8000000000000000ull); }
    if (d_isnan(x)) { *ip = x; return x; }
    int ex = (int)((d2u(x) >> 52) & 0x7ff) - 1023;
    if (ex >= 52) { *ip = x; return u2d(d2u(x) & 0x8000000000000000ull); }
    if (ex < 0) { *ip = u2d(d2u(x) & 0x8000000000000000ull); return x; }
    uint64_t m = (1ull << (52 - ex)) - 1; double i = u2d(d2u(x) & ~m);
    *ip = i; double f = x - i; return f == 0 ? u2d(d2u(x) & 0x8000000000000000ull) : f;
}
double fmod(double x, double y)
{
    if (d_isnan(x) || d_isnan(y) || d_isinf(x) || y == 0) return D_NAN();
    if (d_isinf(y) || x == 0) return x;
    ld a = d_abs(x), b = d_abs(y); unsigned short sw;
    do { __asm__("fprem; fnstsw %1" : "+t"(a), "=a"(sw) : "u"(b) : "cc"); } while (sw & 0x400);
    double r = (double)a; return d_neg(x) ? -r : r;
}

static ld l_exp(ld x)
{
    const ld LOG2E = 1.44269504088896340735992468100189214L, HI = 6.93147180369123816490e-01L, LO = 1.90821492927058770002e-10L;
    ld k = l_rint(x * LOG2E); ld r = (x - k * HI) - k * LO; ld s = 1;
    for (int n = 20; n >= 1; n--) s = 1 + r / n * s;
    int ki = (int)k;
    if (ki > 16380) return s * l_pow2(16380) * l_pow2(ki - 16380 > 3 ? 3 : ki - 16380);
    if (ki < -16380) return s * l_pow2(-16380);
    return s * l_pow2(ki);
}
double exp(double x)
{
    if (d_isnan(x)) return x;
    if (x > 710) return D_INF();
    if (x < -746) return 0;
    return (double)l_exp(x);
}
/* ln(x) voor eindige x>0 (double-invoer); *e2 niet nodig */
static ld l_log_d(double x, int want2, int *pow2exact)
{
    const ld HI = 6.93147180369123816490e-01L, LO = 1.90821492927058770002e-10L;
    int e; double m = frexp(x, &e);
    if (pow2exact) *pow2exact = (m == 0.5);
    ld mm = m; if (mm < 0.70710678118654752440L) { mm *= 2; e--; }
    ld f = mm - 1, s = f / (2 + f), s2 = s * s, sum = 0;
    for (int n = 14; n >= 0; n--) sum = 1.0L / (2 * n + 1) + s2 * sum;
    (void)want2;
    return (ld)e * HI + (2 * s * sum + (ld)e * LO);
}
static double log_pre(double x, int *special)
{
    *special = 1;
    if (d_isnan(x)) return x;
    if (x < 0) return D_NAN();
    if (x == 0) return -D_INF();
    if (d_isinf(x)) return x;
    *special = 0; return 0;
}
double log(double x) { int sp; double r = log_pre(x, &sp); return sp ? r : (double)l_log_d(x, 0, 0); }
double log10(double x) { int sp; double r = log_pre(x, &sp); return sp ? r : (double)(l_log_d(x, 0, 0) * 0.434294481903251827651128918916605082L); }
double log2(double x)
{
    int sp; double r = log_pre(x, &sp); if (sp) return r;
    int p2; ld l = l_log_d(x, 0, &p2);
    if (p2) { int e; frexp(x, &e); return (double)(e - 1); }
    return (double)(l * 1.44269504088896340735992468100189214L);
}

/* x reduceren op [-pi/4, pi/4]; *q = kwadrant mod 4 */
static ld l_reduce(ld x, int *q)
{
    const ld TWO_OVER_PI = 0.636619772367581343075535053490057448L;
    const ld P1 = 1.57079632673412561417e+00L, P2 = 6.07710050630396597660e-11L, P3 = 2.02226624871116645580e-21L, P4 = 8.47842766036889956997e-32L;
    if (x > 1e9L || x < -1e9L) { /* grove terugval */
        ld t = x, tp = 6.28318530717958647692528676655900577L; unsigned short sw;
        do { __asm__("fprem; fnstsw %1" : "+t"(t), "=a"(sw) : "u"(tp) : "cc"); } while (sw & 0x400);
        x = t;
    }
    ld k = l_rint(x * TWO_OVER_PI);
    *q = (int)((long long)k & 3);
    return ((x - k * P1) - k * P2 - k * P3) - k * P4;
}
static ld l_sin_k(ld r) { ld r2 = r * r, s = 1; for (int k = 13; k >= 1; k--) s = 1 - r2 / ((2.0L * k) * (2.0L * k + 1)) * s; return r * s; }
static ld l_cos_k(ld r) { ld r2 = r * r, s = 1; for (int k = 13; k >= 1; k--) s = 1 - r2 / ((2.0L * k - 1) * (2.0L * k)) * s; return s; }
static int trig_bad(double x) { return d_isnan(x) || d_isinf(x); }
double sin(double x)
{
    if (trig_bad(x)) return D_NAN(); if (x == 0) return x;
    int q; ld r = l_reduce(x, &q), v;
    switch (q) { case 0: v = l_sin_k(r); break; case 1: v = l_cos_k(r); break; case 2: v = -l_sin_k(r); break; default: v = -l_cos_k(r); }
    return (double)v;
}
double cos(double x)
{
    if (trig_bad(x)) return D_NAN();
    int q; ld r = l_reduce(x, &q), v;
    switch (q) { case 0: v = l_cos_k(r); break; case 1: v = -l_sin_k(r); break; case 2: v = -l_cos_k(r); break; default: v = l_sin_k(r); }
    return (double)v;
}
double tan(double x)
{
    if (trig_bad(x)) return D_NAN(); if (x == 0) return x;
    int q; ld r = l_reduce(x, &q), s = l_sin_k(r), c = l_cos_k(r);
    return (double)((q & 1) ? -c / s : s / c);
}
static ld l_atan(ld x) /* alle x */
{
    int neg = x < 0; if (neg) x = -x; int inv = x > 1; if (inv) x = 1 / x;
    x = x / (1 + l_sqrt(1 + x * x)); x = x / (1 + l_sqrt(1 + x * x));
    ld x2 = x * x, s = 0; for (int n = 16; n >= 0; n--) { s = (n & 1 ? -1.0L : 1.0L) / (2 * n + 1) + x2 * s; }
    ld r = 4 * x * s; if (inv) r = 1.57079632679489661923132169163975144L - r;
    return neg ? -r : r;
}
double atan(double x) { if (d_isnan(x)) return x; return (double)l_atan(x); }
double atan2(double y, double x)
{
    const ld PI = 3.14159265358979323846264338327950288L;
    if (d_isnan(x) || d_isnan(y)) return D_NAN();
    int ny = d_neg(y), nx = d_neg(x);
    if (y == 0) return nx ? (ny ? -(double)PI : (double)PI) : y;
    if (x == 0) return ny ? -(double)(PI / 2) : (double)(PI / 2);
    if (d_isinf(x)) { if (d_isinf(y)) return (double)((nx ? 3 * PI / 4 : PI / 4)) * (ny ? -1 : 1); return nx ? (ny ? -(double)PI : (double)PI) : (ny ? -0.0 : 0.0); }
    if (d_isinf(y)) return ny ? -(double)(PI / 2) : (double)(PI / 2);
    ld r = l_atan((ld)y / (ld)x);
    if (nx) r += ny ? -PI : PI;
    return (double)r;
}
double asin(double x)
{
    if (d_isnan(x) || x > 1 || x < -1) return D_NAN();
    if (x == 0) return x;
    const ld HP = 1.57079632679489661923132169163975144L;
    if (x == 1) return (double)HP; if (x == -1) return -(double)HP;
    ld lx = x; return (double)l_atan(lx / l_sqrt((1 - lx) * (1 + lx)));
}
double acos(double x)
{
    if (d_isnan(x) || x > 1 || x < -1) return D_NAN();
    if (x == 1) return 0;
    if (x == -1) return (double)3.14159265358979323846264338327950288L;
    ld lx = x; return (double)(2 * l_atan(l_sqrt((1 - lx) / (1 + lx))));
}
static ld l_sinh(ld x) /* |x| <= 800 */
{
    ld a = x < 0 ? -x : x, r;
    if (a < 0.5L) { ld x2 = a * a, s = 1; for (int k = 14; k >= 1; k--) s = 1 + x2 / ((2.0L * k) * (2.0L * k + 1)) * s; r = a * s; }
    else { ld e = l_exp(a); r = (e - 1 / e) / 2; }
    return x < 0 ? -r : r;
}
double sinh(double x) { if (d_isnan(x) || x == 0) return x; if (x > 800 || x < -800) return x > 0 ? D_INF() : -D_INF(); return (double)l_sinh(x); }
double cosh(double x)
{
    if (d_isnan(x)) return x; if (x > 800 || x < -800) return D_INF();
    ld e = l_exp(x < 0 ? -(ld)x : (ld)x); return (double)((e + 1 / e) / 2);
}
double tanh(double x)
{
    if (d_isnan(x) || x == 0) return x;
    if (x > 25) return 1; if (x < -25) return -1;
    ld a = x < 0 ? -(ld)x : (ld)x, r;
    if (a < 0.5L) { ld s = l_sinh(a); r = s / l_sqrt(1 + s * s); }
    else { ld e = l_exp(2 * a); r = 1 - 2 / (e + 1); }
    return (double)(x < 0 ? -r : r);
}
static int is_int(double y) { if (d_abs(y) >= 0x1p53) return 1; double ip; modf(y, &ip); return ip == y; }
static int is_odd(double y) { if (d_abs(y) >= 0x1p53 || !is_int(y)) return 0; return fmod(y, 2.0) != 0; }
double pow(double x, double y)
{
    if (y == 0 || x == 1) return 1;
    if (d_isnan(x) || d_isnan(y)) return D_NAN();
    int odd = is_odd(y), xn = d_neg(x), ax_inf = d_isinf(x);
    if (x == 0) { if (y < 0) return (odd && xn) ? -D_INF() : D_INF(); return (odd && xn) ? -0.0 : 0.0; }
    if (d_isinf(y)) { double a = d_abs(x); if (a == 1) return 1; return ((a > 1) == (y > 0)) ? D_INF() : 0; }
    if (ax_inf) { double r = y < 0 ? 0 : D_INF(); return (xn && odd) ? -r : r; }
    if (xn && !is_int(y)) return D_NAN();
    double ax = d_abs(x); ld r;
    if (is_int(y) && d_abs(y) <= 64) {
        unsigned n = (unsigned)(y < 0 ? -y : y); ld b = ax, acc = 1;
        while (n) { if (n & 1) acc *= b; b *= b; n >>= 1; }
        r = y < 0 ? 1 / acc : acc;
    } else {
        ld t = (ld)y * l_log_d(ax, 0, 0);
        if (t > 1000) return (xn && odd) ? -D_INF() : D_INF();
        if (t < -1100) return (xn && odd) ? -0.0 : 0.0;
        r = l_exp(t);
    }
    double d = (double)r; return (xn && odd) ? -d : d;
}

/* ------------------------------------------------------------ strtoul/ull */
static int dval(int c) { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'z') return c - 'a' + 10; if (c >= 'A' && c <= 'Z') return c - 'A' + 10; return 99; }
ull strtoull(const char *s, char **end, int base)
{
    const char *p = s; int neg = 0;
    while (isspace((unsigned char)*p)) p++;
    if (*p == '-' || *p == '+') neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && dval((unsigned char)p[2]) < 16) { p += 2; base = 16; }
    else if (base == 0) base = p[0] == '0' ? 8 : 10;
    if (base < 2 || base > 36) { if (end) *end = (char *)s; return 0; }
    ull v = 0; int any = 0, ovf = 0;
    for (; dval((unsigned char)*p) < base; p++) {
        unsigned d = (unsigned)dval((unsigned char)*p); any = 1;
        if (v > (ULLONG_MAX - d) / (unsigned)base) ovf = 1; else v = v * (unsigned)base + d;
    }
    if (end) *end = (char *)(any ? p : s);
    if (ovf) return ULLONG_MAX;
    return neg ? (ull)0 - v : v;
}
unsigned long strtoul(const char *s, char **end, int base) { return (unsigned long)strtoull(s, end, base); }

/* ---------------------------------------------------------------- strtod */
static int ci_prefix(const char *p, const char *w) { for (; *w; p++, w++) if (tolower((unsigned char)*p) != *w) return 0; return 1; }
double strtod(const char *s, char **end)
{
    const char *p = s; int neg = 0;
    while (isspace((unsigned char)*p)) p++;
    if (*p == '-' || *p == '+') neg = *p++ == '-';
    if (ci_prefix(p, "inf")) { p += ci_prefix(p, "infinity") ? 8 : 3; if (end) *end = (char *)p; return neg ? -D_INF() : D_INF(); }
    if (ci_prefix(p, "nan")) { p += 3; if (*p == '(') { const char *q = p + 1; while (isalnum((unsigned char)*q) || *q == '_') q++; if (*q == ')') p = q + 1; } if (end) *end = (char *)p; return neg ? -D_NAN() : D_NAN(); }
    ld r; int any = 0;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && (dval((unsigned char)p[2]) < 16 || (p[2] == '.' && dval((unsigned char)p[3]) < 16))) {
        p += 2; ull m = 0; int e2 = 0, nd = 0;
        for (; dval((unsigned char)*p) < 16; p++) { if (nd < 16) { m = m * 16 + (unsigned)dval((unsigned char)*p); if (m) nd++; } else e2 += 4; }
        if (*p == '.') for (p++; dval((unsigned char)*p) < 16; p++) if (nd < 16) { m = m * 16 + (unsigned)dval((unsigned char)*p); if (m) nd++; e2 -= 4; }
        if ((*p == 'p' || *p == 'P')) { const char *q = p + 1; int en = 0, ee = 0; if (*q == '-' || *q == '+') en = *q++ == '-'; if (*q >= '0' && *q <= '9') { for (; *q >= '0' && *q <= '9'; q++) if (ee < 100000) ee = ee * 10 + (*q - '0'); e2 += en ? -ee : ee; p = q; } }
        r = (ld)m; double dr = ldexp((double)r, e2 > 5000 ? 5000 : e2 < -5000 ? -5000 : e2); if (end) *end = (char *)p; return neg ? -dr : dr;
    }
    ull m = 0; int e10 = 0, nd = 0;
    for (; *p >= '0' && *p <= '9'; p++) { any = 1; if (nd < 19) { m = m * 10 + (unsigned)(*p - '0'); if (m) nd++; } else e10++; }
    if (*p == '.') { const char *q = p + 1; if (any || (*q >= '0' && *q <= '9')) { p = q; for (; *p >= '0' && *p <= '9'; p++) { any = 1; if (nd < 19) { m = m * 10 + (unsigned)(*p - '0'); if (m) nd++; e10--; } } } }
    if (!any) { if (end) *end = (char *)s; return 0; }
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1; int en = 0, ee = 0; if (*q == '-' || *q == '+') en = *q++ == '-';
        if (*q >= '0' && *q <= '9') { for (; *q >= '0' && *q <= '9'; q++) if (ee < 100000) ee = ee * 10 + (*q - '0'); e10 += en ? -ee : ee; p = q; }
    }
    if (end) *end = (char *)p;
    double out;
    if (m == 0) out = 0;
    else {
        r = (ld)m;
        if (e10 > 400) out = D_INF(); else if (e10 < -800) out = 0;
        else {
            if (e10 > 0) r *= l_pow10(e10);
            else if (e10 < -300) { r /= l_pow10(300); r /= l_pow10(-e10 - 300); }
            else if (e10 < 0) r /= l_pow10(-e10);
            out = (double)r;
        }
    }
    return neg ? -out : out;
}

/* ---------------------------------------------------------- printf-motor */
typedef struct { char *b; size_t cap, n; } obuf;
static void put(obuf *o, char c) { if (o->n + 1 < o->cap) o->b[o->n] = c; o->n++; }
static void putn(obuf *o, char c, int k) { while (k-- > 0) put(o, c); }
static void puts_n(obuf *o, const char *s, size_t n) { for (size_t i = 0; i < n; i++) put(o, s[i]); }

/* ndig (1..18) significante cijfers van x>0; *e10 = decimale exponent van het eerste cijfer */
static int est_e10(ld x)
{
    int e = (int)(l_log_d((double)x, 0, 0) * 0.4342944819032518L); /* x is een double-waarde; ld->double exact */
    ld v = x / l_pow10(e > 300 ? 300 : e < -300 ? -300 : 0); int ee = e; (void)v;
    for (;;) {
        ld p = ee >= 0 ? x / l_pow10(ee) : x * l_pow10(-ee);
        if (ee < -300) p = x * l_pow10(300) * l_pow10(-ee - 300);
        if (p >= 10) ee++; else if (p < 1) ee--; else return ee;
    }
}
static void get_digits(ld x, int ndig, char *out, int *e10)
{
    if (x == 0) { for (int i = 0; i < ndig; i++) out[i] = '0'; *e10 = 0; return; }
    int e = est_e10(x);
    ld v = e >= 0 ? x / l_pow10(e) : (e < -300 ? x * l_pow10(300) * l_pow10(-e - 300) : x * l_pow10(-e));
    ld sc = l_pow10(ndig - 1);
    ull n = (ull)l_rint(v * sc);
    ull lim = (ull)sc * 10;
    if (n >= lim) { n = (ull)sc; e++; }
    for (int i = ndig - 1; i >= 0; i--) { out[i] = (char)('0' + n % 10); n /= 10; }
    *e10 = e;
}
enum { F_MINUS = 1, F_PLUS = 2, F_SPACE = 4, F_ALT = 8, F_ZERO = 16 };
/* Bouwt de lichaamstekst van %f/%e/%g in tmp (>= 400 bytes), geeft lengte. */
static size_t fmt_float(char *tmp, size_t tcap, ld x, char conv, int prec, int flags)
{
    size_t n = 0; char dg[24]; int e10 = 0, nd;
    int up = conv < 'a'; char lc = (char)(up ? conv + 32 : conv);
    (void)tcap;
    if (prec < 0) prec = 6;
    if (lc == 'f') {
        if (x == 0) { e10 = 0; nd = 1; dg[0] = '0'; }
        else {
            int ee = est_e10(x); nd = ee + 1 + prec;
            if (nd <= 0) { /* alles rondt af naar 0 of naar 1 eenheid op de laatste plaats */
                ld half = 0.5L / l_pow10(prec > 300 ? 300 : prec);
                if (nd == 0 && x >= half && prec <= 300) { dg[0] = '1'; nd = 1; e10 = -prec; } else { dg[0] = '0'; nd = 1; e10 = 0; }
            } else {
                if (nd > 18) nd = 18;
                get_digits(x, nd, dg, &e10);
                if (e10 != ee && nd < 18) { dg[nd++] = '0'; }
            }
        }
        int top = e10 > 0 ? e10 : 0;
        for (int ex = top; ex >= 0; ex--) { int i = e10 - ex; tmp[n++] = (i >= 0 && i < nd) ? dg[i] : '0'; }
        if (prec > 0 || (flags & F_ALT)) tmp[n++] = '.';
        for (int k = 1; k <= prec; k++) { int i = e10 + k; tmp[n++] = (i >= 0 && i < nd) ? dg[i] : '0'; }
        return n;
    }
    int P = lc == 'e' ? prec + 1 : (prec == 0 ? 1 : prec);
    int gen = P > 18 ? 18 : P;
    get_digits(x, gen, dg, &e10);
    for (int i = gen; i < P && i < 23; i++) dg[i] = '0';
    int shown = P < 23 ? P : 23; (void)shown;
    int style_e = lc == 'e';
    if (lc == 'g') style_e = !(e10 >= -4 && e10 < P);
    int fracdigits = P - 1;           /* voor e-stijl */
    if (lc == 'g' && !style_e) fracdigits = P - 1 - e10;
    if (lc == 'g' && !(flags & F_ALT)) { /* trailing nullen weg */
        int last = P - 1; while (last > 0 && (last < gen ? dg[last] : '0') == '0') last--;
        if (style_e) fracdigits = last; else fracdigits = last - e10 > 0 ? last - e10 : 0;
        if (!style_e && fracdigits < 0) fracdigits = 0;
    }
    #define DG(i) ((i) >= 0 && (i) < gen ? dg[i] : '0')
    if (style_e) {
        tmp[n++] = DG(0);
        if (fracdigits > 0 || (flags & F_ALT)) tmp[n++] = '.';
        for (int i = 1; i <= fracdigits; i++) tmp[n++] = DG(i);
        tmp[n++] = up ? 'E' : 'e'; int ex = e10; tmp[n++] = ex < 0 ? '-' : '+'; if (ex < 0) ex = -ex;
        if (ex >= 100) tmp[n++] = (char)('0' + ex / 100); tmp[n++] = (char)('0' + (ex / 10) % 10); tmp[n++] = (char)('0' + ex % 10);
    } else {
        if (e10 >= 0) { for (int i = 0; i <= e10; i++) tmp[n++] = DG(i); }
        else tmp[n++] = '0';
        if (fracdigits > 0 || (flags & F_ALT)) tmp[n++] = '.';
        for (int k = 1; k <= fracdigits; k++) { int i = e10 + k; tmp[n++] = DG(i); }
    }
    #undef DG
    return n;
}
static void emit_padded(obuf *o, const char *pre, size_t npre, const char *body, size_t nb, int width, int flags, int zero_ok)
{
    int pad = width - (int)(npre + nb); if (pad < 0) pad = 0;
    if (flags & F_MINUS) { puts_n(o, pre, npre); puts_n(o, body, nb); putn(o, ' ', pad); }
    else if ((flags & F_ZERO) && zero_ok) { puts_n(o, pre, npre); putn(o, '0', pad); puts_n(o, body, nb); }
    else { putn(o, ' ', pad); puts_n(o, pre, npre); puts_n(o, body, nb); }
}
static int vfmt(obuf *o, const char *f, va_list ap)
{
    for (; *f; f++) {
        if (*f != '%') { put(o, *f); continue; }
        f++; if (*f == '%') { put(o, '%'); continue; }
        int flags = 0, width = 0, prec = -1, lenmod = 0;
        for (;; f++) { if (*f == '-') flags |= F_MINUS; else if (*f == '+') flags |= F_PLUS; else if (*f == ' ') flags |= F_SPACE; else if (*f == '#') flags |= F_ALT; else if (*f == '0') flags |= F_ZERO; else break; }
        if (*f == '*') { width = va_arg(ap, int); if (width < 0) { flags |= F_MINUS; width = -width; } f++; } else while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == '.') { f++; prec = 0; if (*f == '*') { prec = va_arg(ap, int); f++; } else while (*f >= '0' && *f <= '9') prec = prec * 10 + (*f++ - '0'); }
        for (;; f++) { if (*f == 'h') lenmod = lenmod == -1 ? -2 : -1; else if (*f == 'l') lenmod = lenmod == 1 ? 2 : 1; else if (*f == 'z' || *f == 'j' || *f == 't' || *f == 'q') lenmod = 2; else if (*f == 'L') lenmod = 3; else break; }
        char c = *f; char tmp[480]; char pre[4]; size_t np = 0;
        if (!c) break;
        switch (c) {
        case 'c': { char ch = (char)va_arg(ap, int); emit_padded(o, "", 0, &ch, 1, width, flags & ~F_ZERO, 0); break; }
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)"; size_t n = 0; while (s[n] && (prec < 0 || (int)n < prec)) n++; emit_padded(o, "", 0, s, n, width, flags & ~F_ZERO, 0); break; }
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'p': {
            ull v; int neg = 0, base = 10, uc = c == 'X';
            if (c == 'p') { v = (ull)(uintptr_t)va_arg(ap, void *); base = 16; flags |= F_ALT; lenmod = 2; }
            else if (c == 'd' || c == 'i') {
                long long sv = lenmod >= 1 ? (lenmod == 3 ? 0 : va_arg(ap, long long)) : va_arg(ap, int);
                if (lenmod == -1) sv = (short)sv; else if (lenmod == -2) sv = (signed char)sv; else if (lenmod == 1) sv = (long long)(long)sv;
                if (sv < 0) { neg = 1; v = (ull)0 - (ull)sv; } else v = (ull)sv;
            } else {
                base = c == 'o' ? 8 : c == 'u' ? 10 : 16;
                v = lenmod >= 1 ? va_arg(ap, ull) : (ull)va_arg(ap, unsigned);
                if (lenmod == -1) v = (unsigned short)v; else if (lenmod == -2) v = (unsigned char)v; else if (lenmod == 0) v = (unsigned)v;
            }
            int len = 0; char *e = tmp + sizeof tmp, *q = e;
            while (v) { unsigned d = (unsigned)(v % (unsigned)base); *--q = (char)(d < 10 ? '0' + d : (uc ? 'A' : 'a') + d - 10); v /= (unsigned)base; len++; }
            if (prec == 0 && len == 0) { /* %.0d van 0 = leeg */ }
            else if (len == 0) { *--q = '0'; len = 1; }
            while (len < prec && q > tmp + 8) { *--q = '0'; len++; }
            if (c == 'd' || c == 'i') { if (neg) pre[np++] = '-'; else if (flags & F_PLUS) pre[np++] = '+'; else if (flags & F_SPACE) pre[np++] = ' '; }
            else if ((flags & F_ALT) && base == 16 && (c == 'p' || (len && !(len == 1 && *q == '0')))) { pre[np++] = '0'; pre[np++] = uc ? 'X' : 'x'; }
            else if ((flags & F_ALT) && base == 8 && (len == 0 || *q != '0')) *--q = '0', len++;
            emit_padded(o, pre, np, q, (size_t)(e - q), width, flags, prec < 0);
            break;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': {
            double d = lenmod == 3 ? (double)va_arg(ap, long double) : va_arg(ap, double);
            int neg = d_neg(d); np = 0;
            if (neg) pre[np++] = '-'; else if (flags & F_PLUS) pre[np++] = '+'; else if (flags & F_SPACE) pre[np++] = ' ';
            if (d_isnan(d) || d_isinf(d)) { const char *t = d_isnan(d) ? (c < 'a' ? "NAN" : "nan") : (c < 'a' ? "INF" : "inf"); if (d_isnan(d)) np = np && pre[0] == '-' ? 0 : np; emit_padded(o, pre, np, t, 3, width, flags, 0); break; }
            size_t n = fmt_float(tmp, sizeof tmp, d_abs(d), c, prec, flags);
            emit_padded(o, pre, np, tmp, n, width, flags, 1);
            break;
        }
        case 'n': (void)va_arg(ap, int *); break;
        default: put(o, '%'); put(o, c);
        }
    }
    return (int)o->n;
}
int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    obuf o = {buf, n, 0}; int r = vfmt(&o, fmt, ap);
    if (n) buf[o.n < n ? o.n : n - 1] = 0;
    return r;
}
int snprintf(char *buf, size_t n, const char *fmt, ...) { va_list ap; va_start(ap, fmt); int r = vsnprintf(buf, n, fmt, ap); va_end(ap); return r; }

/* --------------------------------------------------------------- FILE-sink */
typedef struct ol_file { int fd; } ol_file;
static ol_file g_stdout_obj = {1};
OLX void *__stdoutp = &g_stdout_obj;
static void sink_write(const char *p, size_t n) { if (g_sink && n) g_sink(g_sink_ud, p, n); }
size_t fwrite(const void *p, size_t sz, size_t cnt, void *fp) { (void)fp; size_t n = sz * cnt; if (sz && n / sz != cnt) return 0; sink_write(p, n); return cnt; }
int fputc(int c, void *fp) { (void)fp; char ch = (char)c; sink_write(&ch, 1); return (unsigned char)c; }
int fprintf(void *fp, const char *fmt, ...)
{
    (void)fp; va_list ap; va_start(ap, fmt); char buf[512];
    int r = vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    if (r < 0) return r;
    if ((size_t)r < sizeof buf) sink_write(buf, (size_t)r);
    else { /* lang: opnieuw, in stukken via arena */
        char *big = malloc((size_t)r + 1);
        if (!big) { sink_write(buf, sizeof buf - 1); return r; }
        va_start(ap, fmt); vsnprintf(big, (size_t)r + 1, fmt, ap); va_end(ap); sink_write(big, (size_t)r); free(big);
    }
    return r;
}

/* ------------------------------------------------------------------ tijd
 * FreeBSD-layout: time_t=int64, clock_t=int32 (CLOCKS_PER_SEC=128), timespec {int64,int64}. */
typedef long long ol_time_t;
struct ol_timespec { long long tv_sec, tv_nsec; };
struct ol_tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; long tm_gmtoff; const char *tm_zone; };
ol_time_t time(ol_time_t *t) { ol_time_t v = (ol_time_t)(now_ms() / 1000); if (t) *t = v; return v; }
int32_t clock(void) { return (int32_t)((now_ms() * 128u) / 1000u); }
int clock_gettime(int id, struct ol_timespec *ts) { (void)id; uint64_t ms = now_ms(); ts->tv_sec = (long long)(ms / 1000); ts->tv_nsec = (long long)(ms % 1000) * 1000000; return 0; }
double difftime(ol_time_t a, ol_time_t b) { return (double)(a - b); }
struct ol_tm *gmtime_r(const ol_time_t *tp, struct ol_tm *r)
{
    ol_time_t t = *tp, days = t / 86400, rem = t % 86400; if (rem < 0) { rem += 86400; days--; }
    r->tm_hour = (int)(rem / 3600); r->tm_min = (int)(rem % 3600 / 60); r->tm_sec = (int)(rem % 60);
    r->tm_wday = (int)((days + 4) % 7); if (r->tm_wday < 0) r->tm_wday += 7;
    ol_time_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    ol_time_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1), m = (int)(mp < 10 ? mp + 3 : mp - 9); if (m <= 2) y++;
    r->tm_mday = d; r->tm_mon = m - 1; r->tm_year = (int)(y - 1900);
    int leap = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)); static const int cum[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    r->tm_yday = cum[m - 1] + d - 1 + (leap && m > 2); r->tm_isdst = 0; r->tm_gmtoff = 0; r->tm_zone = "UTC";
    return r;
}
struct ol_tm *localtime_r(const ol_time_t *tp, struct ol_tm *r) { return gmtime_r(tp, r); }
size_t strftime(char *s, size_t max, const char *f, const struct ol_tm *tm)
{
    static const char *wd[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *mo[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    obuf o = {s, max, 0};
    for (; *f; f++) {
        if (*f != '%') { put(&o, *f); continue; }
        char c = *++f; char t[64]; int n = 0;
        switch (c) {
        case 'Y': n = snprintf(t, sizeof t, "%d", tm->tm_year + 1900); break;
        case 'y': n = snprintf(t, sizeof t, "%02d", (tm->tm_year + 1900) % 100); break;
        case 'm': n = snprintf(t, sizeof t, "%02d", tm->tm_mon + 1); break;
        case 'd': n = snprintf(t, sizeof t, "%02d", tm->tm_mday); break;
        case 'e': n = snprintf(t, sizeof t, "%2d", tm->tm_mday); break;
        case 'H': n = snprintf(t, sizeof t, "%02d", tm->tm_hour); break;
        case 'I': n = snprintf(t, sizeof t, "%02d", tm->tm_hour % 12 ? tm->tm_hour % 12 : 12); break;
        case 'M': n = snprintf(t, sizeof t, "%02d", tm->tm_min); break;
        case 'S': n = snprintf(t, sizeof t, "%02d", tm->tm_sec); break;
        case 'j': n = snprintf(t, sizeof t, "%03d", tm->tm_yday + 1); break;
        case 'p': n = snprintf(t, sizeof t, "%s", tm->tm_hour >= 12 ? "PM" : "AM"); break;
        case 'a': n = snprintf(t, sizeof t, "%.3s", wd[tm->tm_wday % 7]); break;
        case 'A': n = snprintf(t, sizeof t, "%s", wd[tm->tm_wday % 7]); break;
        case 'b': case 'h': n = snprintf(t, sizeof t, "%.3s", mo[tm->tm_mon % 12]); break;
        case 'B': n = snprintf(t, sizeof t, "%s", mo[tm->tm_mon % 12]); break;
        case 'Z': n = snprintf(t, sizeof t, "UTC"); break;
        case 'z': n = snprintf(t, sizeof t, "+0000"); break;
        case 'F': n = snprintf(t, sizeof t, "%d-%02d-%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday); break;
        case 'T': case 'X': n = snprintf(t, sizeof t, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec); break;
        case 'D': case 'x': n = snprintf(t, sizeof t, "%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday, (tm->tm_year + 1900) % 100); break;
        case 'c': n = snprintf(t, sizeof t, "%.3s %.3s %2d %02d:%02d:%02d %d", wd[tm->tm_wday % 7], mo[tm->tm_mon % 12], tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_year + 1900); break;
        case 'n': n = snprintf(t, sizeof t, "\\n"); t[0] = '\n'; n = 1; break;
        case 't': t[0] = '\t'; n = 1; break;
        case '%': t[0] = '%'; n = 1; break;
        case 0: f--; n = 0; break;
        default: t[0] = '%'; t[1] = c; n = 2;
        }
        for (int i = 0; i < n; i++) put(&o, t[i]);
    }
    if (o.n >= max) { if (max) s[0] = 0; return 0; }
    s[o.n] = 0; return o.n;
}
