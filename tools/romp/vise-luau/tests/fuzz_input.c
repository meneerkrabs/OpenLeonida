/* Gerandomiseerde invoertest voor de bytecode-invoerformaat-parser.
 *
 * Roept ol_bc_complete() uit menu-link/src-vise/vise_script_manager.c aan met
 * willekeurige invoer en mutaties van het seed-corpus in tests/scripts/
 * (*.luauc, de voorgecompileerde bytecode). De parser controleert de lengte en
 * volledigheid van de bytecode-stream vóór luau_load; deze test richt zich op
 * de parser zelf, niet op het uitvoeren van willekeurige (per contract
 * vertrouwde) bytecode.
 *
 * Bouwen vanuit tools/romp/vise-luau met de san-vlaggen:
 *   flags="-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror -I. -Ibindings/src -Iloader/src -I../sdk-integratie/include -I../sdk-integratie/vendor/VISE/sdk/include -isystem luau/VM/include -isystem luau/Compiler/include"
 *   opts="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
 *   clang $flags $opts -c tests/fuzz_input.c -o build/san/fuzz_input.o
 *   clang++ $opts build/san/bindings.o build/san/host.o build/san/fuzz_input.o build/san/embed.o [alle VM-objecten onder build/vm/VM/src] -o build/san/fuzz_input
 * Draaien: build/san/fuzz_input [seconden] [seed] [corpusmap]
 * (standaard 30 seconden, seed 0xC0FFEE1234567890, corpus tests/scripts).
 */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* De parser is static in de script-manager; include de vertalingseenheid zodat
 * de test hem rechtstreeks kan aanroepen zonder productiecode aan te passen. */
#include "../menu-link/src-vise/vise_script_manager.c"

#define FZ_MAX_INPUT (64u * 1024u)
#define FZ_MAX_SEEDS 64u

typedef struct {
    unsigned char *data;
    size_t size;
} fz_blob;

static uint64_t fz_rng_state;

static uint64_t fz_rand(void)
{
    uint64_t x = fz_rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    fz_rng_state = x;
    return x * 2685821657736338717ULL;
}

static uint32_t fz_below(uint32_t n)
{
    return (uint32_t)(fz_rand() >> 32) % n;
}

static int fz_name_cmp(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static bool fz_read_file(const char *path, unsigned char **out_data, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long end = ftell(f);
    if (end <= 0 || (unsigned long)end > FZ_MAX_INPUT || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return false;
    }
    size_t size = (size_t)end;
    unsigned char *data = malloc(size);
    if (!data) {
        fclose(f);
        return false;
    }
    size_t got = fread(data, 1, size, f);
    fclose(f);
    if (got != size) {
        free(data);
        return false;
    }
    *out_data = data;
    *out_size = size;
    return true;
}

static size_t fz_load_corpus(const char *dir, fz_blob *seeds, size_t max_seeds)
{
    DIR *d = opendir(dir);
    if (!d) {
        fprintf(stderr, "fuzz_input: corpus %s: %s\n", dir, strerror(errno));
        return 0;
    }
    char *names[FZ_MAX_SEEDS];
    size_t count = 0;
    for (struct dirent *ent = readdir(d); ent; ent = readdir(d)) {
        size_t len = strlen(ent->d_name);
        if (len < 7 || strcmp(ent->d_name + len - 6, ".luauc") != 0)
            continue;
        if (count >= max_seeds)
            break;
        size_t need = strlen(dir) + 1 + len + 1;
        char *path = malloc(need);
        char *copy = malloc(len + 1);
        if (!path || !copy) {
            free(path);
            free(copy);
            continue;
        }
        snprintf(path, need, "%s/%s", dir, ent->d_name);
        memcpy(copy, ent->d_name, len + 1);
        unsigned char *data = NULL;
        size_t size = 0;
        if (fz_read_file(path, &data, &size)) {
            seeds[count].data = data;
            seeds[count].size = size;
            names[count] = copy;
            count++;
        } else {
            free(copy);
        }
        free(path);
    }
    closedir(d);
    /* Namen alleen voor deterministische volgorde; blobs blijven in leven. */
    if (count > 1) {
        char *order[FZ_MAX_SEEDS];
        fz_blob sorted[FZ_MAX_SEEDS];
        for (size_t i = 0; i < count; i++)
            order[i] = names[i];
        qsort(order, count, sizeof order[0], fz_name_cmp);
        for (size_t i = 0; i < count; i++) {
            for (size_t j = 0; j < count; j++) {
                if (names[j] == order[i]) {
                    sorted[i] = seeds[j];
                    break;
                }
            }
        }
        for (size_t i = 0; i < count; i++) {
            free(order[i]);
            seeds[i] = sorted[i];
        }
    } else {
        for (size_t i = 0; i < count; i++)
            free(names[i]);
    }
    for (size_t i = count; i < max_seeds; i++)
        seeds[i] = (fz_blob){NULL, 0};
    return count;
}

static size_t fz_random_input(unsigned char *buf, size_t cap)
{
    size_t len = fz_below((uint32_t)(cap + 1));
    for (size_t i = 0; i < len; i++)
        buf[i] = (unsigned char)fz_rand();
    if (len && (fz_rand() & 3u) != 0)
        buf[0] = 14; /* de manager roept de parser alleen aan bij versiebyte 14 */
    return len;
}

static size_t fz_mutate(unsigned char *buf, size_t cap, const fz_blob *seeds, size_t nseeds)
{
    const fz_blob *seed = &seeds[fz_below((uint32_t)nseeds)];
    size_t len = seed->size;
    if (len > cap)
        len = cap;
    memcpy(buf, seed->data, len);
    unsigned edits = 1 + fz_below(24);
    for (unsigned e = 0; e < edits; e++) {
        switch (fz_below(10)) {
        case 0:
            if (len)
                buf[fz_below((uint32_t)len)] ^= (unsigned char)(1u << fz_below(8));
            break;
        case 1:
            if (len)
                buf[fz_below((uint32_t)len)] = (unsigned char)fz_rand();
            break;
        case 2:
            if (len) {
                static const unsigned char interesting[] = {0x00, 0x01, 0x03, 0x0e, 0x7f, 0x80, 0xff};
                buf[fz_below((uint32_t)len)] = interesting[fz_below((uint32_t)sizeof interesting)];
            }
            break;
        case 3:
            if (len >= 2) {
                uint16_t v = (uint16_t)fz_rand();
                size_t at = fz_below((uint32_t)(len - 1));
                memcpy(buf + at, &v, 2);
            }
            break;
        case 4:
            if (len >= 4) {
                uint32_t v = (uint32_t)fz_rand();
                size_t at = fz_below((uint32_t)(len - 3));
                memcpy(buf + at, &v, 4);
            }
            break;
        case 5:
            if (len > 1) {
                size_t at = fz_below((uint32_t)len);
                size_t n = 1 + fz_below((uint32_t)(len - at));
                memmove(buf + at, buf + at + n, len - at - n);
                len -= n;
            }
            break;
        case 6: {
            size_t n = 1 + fz_below(32);
            if (n > cap - len)
                n = cap - len;
            if (n) {
                size_t at = fz_below((uint32_t)(len + 1));
                memmove(buf + at + n, buf + at, len - at);
                for (size_t i = 0; i < n; i++)
                    buf[at + i] = (unsigned char)fz_rand();
                len += n;
            }
            break;
        }
        case 7:
            len = fz_below((uint32_t)(len + 1));
            break;
        case 8:
            if (len && len < cap) {
                size_t at = fz_below((uint32_t)len);
                size_t n = 1 + fz_below((uint32_t)(len - at));
                if (n > cap - len)
                    n = cap - len;
                size_t pos = fz_below((uint32_t)(len + 1));
                memmove(buf + pos + n, buf + pos, len - pos);
                /* Kopieer van de oude positie (verschoven als at >= pos). */
                size_t src = at >= pos ? at + n : at;
                memmove(buf + pos, buf + src, n);
                len += n;
            }
            break;
        default: {
            const fz_blob *other = &seeds[fz_below((uint32_t)nseeds)];
            size_t take = other->size < len ? other->size : len;
            if (take) {
                size_t at = fz_below((uint32_t)(len - take + 1));
                memcpy(buf + at, other->data, take);
            } else if (len) {
                buf[0] = 14;
            }
            break;
        }
        }
    }
    return len;
}

static double fz_now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
    double seconds = argc > 1 ? strtod(argv[1], NULL) : 30.0;
    uint64_t seed = argc > 2 ? strtoull(argv[2], NULL, 0) : 0xC0FFEE1234567890ULL;
    const char *corpus = argc > 3 ? argv[3] : "tests/scripts";
    if (!(seconds > 0.0) || !(seconds < 3600.0)) {
        fprintf(stderr, "usage: %s [seconds 0..3599] [seed] [corpusdir]\n", argv[0]);
        return 2;
    }
    fz_rng_state = seed ? seed : 0x9E3779B97F4A7C15ULL;

    fz_blob seeds[FZ_MAX_SEEDS];
    size_t nseeds = fz_load_corpus(corpus, seeds, FZ_MAX_SEEDS);
    if (!nseeds) {
        fprintf(stderr, "fuzz_input: geen *.luauc seeds in %s\n", corpus);
        return 1;
    }

    unsigned char *buf = malloc(FZ_MAX_INPUT);
    if (!buf) {
        fprintf(stderr, "fuzz_input: geen geheugen\n");
        return 1;
    }
    setbuf(stdout, NULL);
    printf("FUZZ_INPUT START seconds=%.1f seed=%llu corpus=%s seeds=%zu\n", seconds,
           (unsigned long long)seed, corpus, nseeds);

    double start = fz_now();
    double deadline = start + seconds;
    unsigned long long iterations = 0, accepted = 0, accepted14 = 0;
    for (;;) {
        if ((iterations & 255u) == 0 && fz_now() >= deadline)
            break;
        size_t len = (fz_rand() & 7u) == 0 ? fz_random_input(buf, FZ_MAX_INPUT)
                                           : fz_mutate(buf, FZ_MAX_INPUT, seeds, nseeds);
        bool complete = ol_bc_complete(buf, len);
        iterations++;
        if (!complete)
            continue;
        accepted++;
        if (len && buf[0] == 14)
            accepted14++;
    }
    double elapsed = fz_now() - start;
    printf("FUZZ_INPUT PASS seconds=%.1f iterations=%llu accepted=%llu accepted14=%llu\n",
           elapsed, iterations, accepted, accepted14);
    for (size_t i = 0; i < nseeds; i++)
        free(seeds[i].data);
    free(buf);
    return 0;
}
