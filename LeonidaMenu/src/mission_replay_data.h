#ifndef LEONIDA_MISSION_REPLAY_DATA_H
#define LEONIDA_MISSION_REPLAY_DATA_H
/* De missiontabel uit v0.6, één op één overgenomen uit de menu-ELF.

 * Bron: LeonidaMenu v0.6, vaddr 0xf9380 (file offset 0xfa380), 111 records van
 * 24 bytes. Layout per record in v0.6: vier 32-bits hashes, dan startslot,
 * slotcount, hoofdstuk en lockvlag. Zie docs/metingen/mission-replay-tabel.md.
 *
 * hash0 = titel op de lijstpagina (v0.6 p216, rijbouw op 0xa0c65)
 * hash1 = missienaam voor de rij "Replayed" en de detailtitel (0xa0b4b, 0xb777c)
 * hash2/hash3 = hashes van alternatieve endings van dezelfde missie
 *
 * Namen staan niet in de tabel: v0.6 haalt ze via GAME_LABEL_LOOKUP
 * (offset 0x3d1dc90). Daarom geeft deze module een hash terug en niet een string.
 */
#include <stdint.h>

typedef struct MrRecord {
    uint32_t hash[4];
    uint8_t start;    /* eerste slot in de v0.6-statusarrays 0xf9090 / 0xf9130 */
    uint8_t slots;    /* aantal slots, 1..5 (extra slots = alternatieve endings) */
    uint8_t chapter;  /* 0 = Other missions, 1..5 = Chapter 1..5 */
    uint8_t locked;   /* 1 = "Locked" in v0.6, statuscode 6 */
} MrRecord;

#define MR_COUNT 111
#define MR_CHAPTERS 6

extern const MrRecord mr_records[MR_COUNT];

#endif
