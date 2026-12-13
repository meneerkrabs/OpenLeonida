#include "mission_replay.h"
#include "globals.h"

/* Statische hoofdstuktitels, gelijk aan de tabel op v0.6 0xd1e10. */
static const char* const kChapters[MR_CHAPTERS] = {
    "Other missions", "Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4", "Chapter 5",
};

/* Eén opzoeking in de labelcache; zet de hash in de wachtrij als hij nog niet
 * bekend is. Zelfde patroon als tick_label in gfx_tick.c, maar hier als eigen
 * functie zodat mission_replay geen static van een andere module nodig heeft. */
static const char* label_lookup(uint32_t hash, const char* fallback)
{
    if (!hash) return fallback;
    for (unsigned i = 0; i < 64; ++i) {
        if (g_lbl[i].hash != hash) continue;
        return (g_lbl[i].ready && g_lbl[i].text[0]) ? g_lbl[i].text : fallback;
    }
    if (!g_lblQuiet) {
        unsigned slot = (unsigned)g_lblNext++ & 63u;
        g_lbl[slot].ready = 0;
        g_lbl[slot].hash = hash;
        g_lbl[slot].text[0] = 0;
    }
    return fallback;
}

int mr_chapter_count(int chapter)
{
    int n = 0;
    if (chapter < 0 || chapter >= MR_CHAPTERS) return 0;
    for (int i = 0; i < MR_COUNT; ++i)
        if ((int)mr_records[i].chapter == chapter) ++n;
    return n;
}

int mr_chapter_row(int chapter, int row)
{
    if (chapter < 0 || chapter >= MR_CHAPTERS || row < 0) return -1;
    for (int i = 0; i < MR_COUNT; ++i) {
        if ((int)mr_records[i].chapter != chapter) continue;
        if (row-- == 0) return i;
    }
    return -1;
}

const char* mr_chapter_title(int chapter)
{
    if (chapter < 0 || chapter >= MR_CHAPTERS) return "?";
    return kChapters[chapter];
}

uint32_t mr_title_hash(int rec)
{
    return (rec >= 0 && rec < MR_COUNT) ? mr_records[rec].hash[0] : 0u;
}

uint32_t mr_name_hash(int rec)
{
    return (rec >= 0 && rec < MR_COUNT) ? mr_records[rec].hash[1] : 0u;
}

int mr_slots(int rec)
{
    return (rec >= 0 && rec < MR_COUNT) ? (int)mr_records[rec].slots : 0;
}

int mr_locked(int rec)
{
    return (rec >= 0 && rec < MR_COUNT) ? (int)mr_records[rec].locked : 0;
}

const char* mr_title(int rec, const char* fallback)
{
    if (rec < 0 || rec >= MR_COUNT) return fallback ? fallback : "?";
    return label_lookup(mr_records[rec].hash[0], fallback ? fallback : "?");
}

void mr_prime_chapter(int chapter)
{
    if (chapter < 0 || chapter >= MR_CHAPTERS) return;
    for (int i = 0; i < MR_COUNT; ++i) {
        if ((int)mr_records[i].chapter != chapter) continue;
        (void)label_lookup(mr_records[i].hash[0], 0);
        /* hash1 is de naam die de detailpagina en de rij "Replayed" tonen */
        (void)label_lookup(mr_records[i].hash[1], 0);
    }
}
