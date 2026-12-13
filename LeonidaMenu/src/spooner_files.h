#ifndef OL_SPOONER_FILES_H
#define OL_SPOONER_FILES_H
#include <stdbool.h>
#include <stdint.h>
#include "types.h"
/* Object Spooner > "Saved maps (XML)" and "Saved vehicles (XML)" (Leonida v0.6 pages 186 and 187).
 *
 * Both are folder pages: three fixed rows, then one row per XML file of the folder (at most 200), then one info row
 * ("More files not shown") only when the folder holds more than 201 files. Entering the page drops the previous listing, so the tick lists the folder again. The row
 * builder, the row count, the action guard and the request token follow the v0.6 menu (spooner_files.c quotes the
 * .text addresses). The folder layout, the file name rule and the XML text follow the v0.6 loader, because in v0.6
 * the loader's resident helper lists, reads, writes and deletes these files (cx_op / cx_scan / cx_new / sx_text).
 *
 * Threads: spooner_files_count(), _item(), _action() and _enter() run in the pad hook or a row builder and never
 * touch the game. spooner_files_tick() runs on the script thread: it drives the folder listing, the keyboard and
 * the save, and it starts a map load through map_loader.c.
 *
 * Page numbers of this port. v0.6 numbers them 186 and 187, but this tree already gives those to the XML Community
 * pages (xml_slots_menu.h: XML_SLOTS_GARAGE_PAGE / XML_SLOTS_OUTFIT_PAGE), so the Spooner pages take free numbers. */
#define OL_SPOONER_FILES_MAPS 190
#define OL_SPOONER_FILES_VEHICLES 191

#define SPF_FILES_MAX 200u   /* v0.6 helper lists at most 0xc8 files per answer (loader cx_op 0x1e779) */
#define SPF_ENTRIES_MAX 72u  /* v0.6 menu FUN_001a884f refuses entry 0x48; loader cx_scan "too many entries (72)" */
#define SPF_OBJECTS_MAX 32u  /* v0.6 loader cx_scan per-type table 0x4b1a30: object = 32, vehicle = 8, ped = 32 */
#define SPF_FILE_MAX 96u     /* directory entry name as kept for a spawn or a delete */

/* One file of the folder: the root attributes name= and author= (v0.6 record 0x58 bytes: name[0x20], author[0x38])
 * and, for this port, the file name itself. */
typedef struct { char name[32]; char author[56]; char file[SPF_FILE_MAX]; } SpoonerFile;

int spooner_files_page(int page);
const char* spooner_files_title(int page);
int spooner_files_enter(int page);            /* pad hook, before the page opens; always 1 */
int spooner_files_count(int page);            /* rows, also while the folder is not listed yet (3) */
int spooner_files_item(int page, int row, MenuItem* item, char* label);
/* pad hook. Handles action 0x43 (v0.6 file-page action) of these two pages and queues the work for the tick.
 * 1 = row of this module, 0 = not ours. The queue holds one request: a second one gets the fail sound, like the
 * v0.6 mailbox DAT_0025d6c8 that is taken with one compare-exchange (.text 0xac219). */
int spooner_files_action(int page, uint8_t action, int arg);
int spooner_files_osk_busy(void);             /* while a name or author prompt of a save is open */
void spooner_files_tick(void);                /* script thread, after map_loader_tick() */
const char* spooner_files_status(void);       /* last notification text of this module */
int spooner_files_map_active(void);           /* 1 while a spawn started here is loading */
/* The file name behind row index (row - 3) of the maps page: what "Spawn" hands to map_load_begin_dir(). */
int spooner_files_map_file(int index, char* out, unsigned cap);
/* Model hash of the car of the vehicle build that was spawned last (0 when the file did not yield one). The
 * spawner itself is not wired here: hook_vehicle.inc has no request-by-model entry point yet. */
uint64_t spooner_files_build_model(void);
/* Model hash -> display name for <HashName> (0 leaves the hex form). Script thread and row builder never call it
 * at the same time as the installer: install once at start-up. */
void spooner_files_set_name_hook(const char* (*hook)(uint64_t model));
/* Pure: the v0.6 request token of a file row (.text 0xac1fd..0xac21a). */
uint32_t spooner_files_token(int kind, int index, int cross);
void spooner_files_reset(void);               /* host tests and a new game session */

/* Wiring into the menu (not done in this tree; the central files belong to the integrator):
 *  - items.c, row count:   if (spooner_files_page(page)) return spooner_files_count(page);   (before the kPages lookup)
 *  - items.c, row builder: if (spooner_files_page(page)) return spooner_files_item(page, index, item, label);
 *  - pad.c, row activated: if (!spooner_files_action(g_page, item->action, item->arg)) <usual fail sound>;
 *  - pad.c, opening a page: spooner_files_enter(page);
 *  - script tick:          spooner_files_tick();   right after map_loader_tick(), same thread
 *  - LeonidaMenu/Makefile:  spooner_files.c in the menu sources. */
#endif
