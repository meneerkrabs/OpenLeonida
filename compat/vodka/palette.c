/* Fictional VWF1 format: up to 32 color records, each with a four-letter
 * key and one swatch byte. Two fixed labels only. No executable image,
 * arbitrary byte-pattern language, engine names or callable addresses. */
#include "host.h"
#include "internal.h"
#include <string.h>

static void *color(const char *label, int *count)
{
    if (count) *count = 0;
    if (!vw_palette_ready() || !label) return NULL;
    size_t size;
    unsigned char *table = getGameImage(&size);
    if (!table || memcmp(table, "VWF1", 4)) return NULL;
    void *first = NULL;
    int hits = 0;
    for (size_t pos = 4; pos + 5 <= size && hits < 16; pos += 5) {
        if (memcmp(table + pos, label, 4)) continue;
        if (!hits) first = table + pos;
        ++hits;
    }
    if (count) *count = hits;
    return first;
}

void *patternFind(const char *pattern, int *count)
{
    const char *label = NULL;
    if (pattern && (!strcmp(pattern, "42 4C 55 45") || !strcmp(pattern, "42 4C 55 45 ?") ||
                    !strcmp(pattern, "42 4C 55 45 ??")))
        label = "BLUE";
    if (pattern && (!strcmp(pattern, "47 4F 4C 44") || !strcmp(pattern, "47 4F 4C 44 ?") ||
                    !strcmp(pattern, "47 4F 4C 44 ??")))
        label = "GOLD";
    return color(label, count);
}

void *gameFn(const char *name)
{
    if (name && !strcmp(name, "fixture.blue")) return color("BLUE", NULL);
    if (name && !strcmp(name, "fixture.gold")) return color("GOLD", NULL);
    return NULL;
}

int getPatterns(char *out, int cap)
{
    static const char *const descriptions[] = {
        "0 of 2 fixture patterns resolved; not found: fixture.blue, fixture.gold",
        "1 of 2 fixture patterns resolved; not found: fixture.gold",
        "1 of 2 fixture patterns resolved; not found: fixture.blue", "2 of 2 fixture patterns resolved"};
    unsigned mask = (gameFn("fixture.blue") != NULL) | ((gameFn("fixture.gold") != NULL) << 1);
    const char *text = vw_palette_ready() ? descriptions[mask] : "";
    vw_copy_text(out, cap, text);
    return (int)strlen(text);
}
