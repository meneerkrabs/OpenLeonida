#ifndef LEONIDA_MISSION_REPLAY_H
#define LEONIDA_MISSION_REPLAY_H
/* Mission Replay (v0.6 p215/p216/p217) zonder de game aan te raken.

 * De tabel met 111 missies is statisch overgenomen uit de v0.6-menu-ELF (zie
 * mission_replay_data.h). Deze module groepeert hem per hoofdstuk en levert per
 * record de titelhash. De namen zelf komen in v0.6 uit GAME_LABEL_LOOKUP; hier
 * lopen ze via de bestaande labelcache (g_lbl, gevuld door label_refresh in
 * teleport.c), zodat een rij na één tick zijn naam heeft.
 *
 * Wat deze module NIET doet, en waarom: de live status ("Done", "Not done",
 * "Several endings", "Replay on", "Locked") komt in v0.6 uit de statcontainer
 * op game+0xc759118 via 0x631b0 en uit de save-scan op game+0xc754770. Die
 * adressen staan niet in deze port, dus status blijft onbekend tot dat pad
 * gemeten is. Alleen de lockvlag komt uit de tabel zelf.
 */
#include <stdint.h>
#include "mission_replay_data.h"

/* Aantal records in een hoofdstuk (0..5). */
int mr_chapter_count(int chapter);

/* Recordindex van de rij-de missie in een hoofdstuk, of -1 buiten bereik. */
int mr_chapter_row(int chapter, int row);

/* Statische titel van een hoofdstuk, zoals v0.6 die op p216 toont. */
const char* mr_chapter_title(int chapter);

/* Titelhash (hash0) en naamhash (hash1) van een record, 0 buiten bereik. */
uint32_t mr_title_hash(int rec);
uint32_t mr_name_hash(int rec);

/* Aantal endings van een record (1..5) en de lockvlag. */
int mr_slots(int rec);
int mr_locked(int rec);

/* Naam van een record via de labelcache; fallback zolang de lookup nog loopt.
 * Geeft nooit NULL: zonder naam komt de fallback terug. */
const char* mr_title(int rec, const char* fallback);

/* Zet de labelcache klaar voor alle records van een hoofdstuk (hooguit 64 slots,
 * dus v0.6 doet hetzelfde per zichtbare pagina). */
void mr_prime_chapter(int chapter);

#endif
