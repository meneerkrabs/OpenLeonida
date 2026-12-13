#ifndef LEONIDA_SPOONER_FILES_H
#define LEONIDA_SPOONER_FILES_H
/* Spooner > Saved maps (XML) / Saved vehicles (XML): pages 186 / 187 of leonida06-menu.elf.
 *
 * What is transcribed: the two static row groups (ELF 0xd1670 / 0xd1730), the action 0x43 argument encoding
 * (.text 0xabe40, 0x9fbfd), the map index record (0x15d6cc count, 0x15d6f0 base, stride 0x58, name at +0x868)
 * and the SpoonerPlacements XML writer that the v0.6 loader helper performs (the menu only posts "cxml: op kind").
 * The writer emits exactly what map_xml.c reads, so save -> load round-trips bit-exactly (tested).
 *
 * What is NOT here: collecting live placements. v0.6 asks the game for the model of every roster entity; no
 * GET_ENTITY_MODEL handler is in tools/game/native_handlers.tsv, so spooner_files_collect() is inert and returns
 * SPOONER_FILES_BLOCKED_COLLECT. Everything below it works on caller supplied MapPlacement arrays.
 * "v0.6 0x.." comments are .text offsets for tools/v06_port.py --verify (BIAS 0x400000). */
#include <stdint.h>
#include <stddef.h>
#include "map_xml.h"

#define SPOONER_FILES_PAGE_MAPS       186 /* v0.6 .text 0x2a8ba: cmpl $0xba, page word 0x128760 */
#define SPOONER_FILES_PAGE_VEHICLES   187 /* v0.6 .text 0x2a8ca: cmpl $0xbb */
#define SPOONER_FILES_ACTION          0x43 /* v0.6 .text 0x9fc05: movb $0x43 */
#define SPOONER_FILES_OPEN_BASE       0x100 /* v0.6 .text 0x9fbfd: leal 0x100(%r12): file i -> arg 0x100 + i */
#define SPOONER_FILES_GROUP_MAPS      4  /* v0.6 .text 0x2a8de: pushq $4 (page 186), word 0x15d6e0 */
#define SPOONER_FILES_GROUP_VEHICLES  5  /* v0.6 .text 0x9fba4: pushq $5 (page 187) */
#define SPOONER_FILES_SAVE_MAPS_ARG   0x41
#define SPOONER_FILES_RELOAD_MAPS_ARG 0x40
#define SPOONER_FILES_SAVE_VEH_ARG    0x51
#define SPOONER_FILES_RELOAD_VEH_ARG  0x50
#define SPOONER_FILES_INDEX_COUNT     0x15d6cc /* menu .bss: entries listed, clamped to 0xc9 (v0.6 .text 0x2acd1: cmpl $0xc9) */
#define SPOONER_FILES_INDEX_BASE      0x15d6f0 /* menu .bss: pointer to the 0x58 byte entry array, allocated 0x9148 bytes */
#define SPOONER_FILES_INDEX_MAX       0xc9
#define SPOONER_FILES_ENTRY_STRIDE    0x58 /* v0.6 .text 0x9fbe2: imulq $0x58 */
#define SPOONER_FILES_ENTRY_NAME_OFF  0x868 /* v0.6 .text 0x9fbe6: leaq 0x868(%rax,%r15) */
#define SPOONER_FILES_ENTRY_GOOD_OFF  0x888 /* byte 0 = unreadable "bad" entry (.text 0x9fc41) */
#define SPOONER_FILES_LABEL_MAX       0x46 /* v0.6 .text 0x9fc94: pushq $0x46 */
#define SPOONER_FILES_MORE_LABEL      "More files not shown" /* rodata 0xdf8e4 */
#define SPOONER_FILES_FOLDER_MAPS     "/data/leonida/xml/maps/"
#define SPOONER_FILES_FOLDER_VEHICLES "/data/leonida/xml/vehicles/" /* port choice: no string for it in the v0.6 menu ELF */

typedef enum {
	SPOONER_FILES_OK = 0,
	SPOONER_FILES_BAD_ARG = -1,
	SPOONER_FILES_NO_SPACE = -2,
	SPOONER_FILES_BLOCKED_COLLECT = -3, /* no entity -> model native: placements cannot be read from the world */
	SPOONER_FILES_BLOCKED_VEHICLE = -4  /* vehicle + attachment XML schema has no v0.6 evidence in the menu ELF (loader side) */
} SpoonerFilesResult;

typedef enum { SPOONER_FILES_OP_NONE = 0, SPOONER_FILES_OP_SAVE, SPOONER_FILES_OP_RELOAD, SPOONER_FILES_OP_OPEN } SpoonerFilesOp;
typedef struct SpoonerFilesAction { SpoonerFilesOp op; int group; int file; } SpoonerFilesAction;

/* Decode an action 0x43 argument of page 186/187: save (low nibble 1, <0x100), reload (low nibble 0, <0x100),
 * open file i (>= 0x100). group = (arg >> 4) & 7 (v0.6 .text 0xabe4a bextr 0x304). Returns 0 when not a row of this page. */
int spooner_files_decode(int page, int32_t arg, SpoonerFilesAction* out);

/* Static rows of a page, in menu order: type 0 = action row, 4 = divider text. */
typedef struct SpoonerFilesRow { uint8_t type; uint8_t action; int32_t arg; const char* label; } SpoonerFilesRow;
int spooner_files_static_rows(int page, const SpoonerFilesRow** rows); /* count, 0 for another page */

/* Name rules of a file the row opens: same as map_name_valid (letters digits space _ - ; ".xml"). */
int spooner_files_name_ok(const char* name);
/* Build "<folder><name>" (name may be given without .xml; it is appended). Returns length or SPOONER_FILES_BAD_ARG / NO_SPACE. */
int spooner_files_path(int page, const char* name, char* out, size_t cap);
/* Next free "<prefix>N.xml" name against an existing-names list (strcmp order, as ol_fs_list returns). */
int spooner_files_next_name(const char* prefix, const char* names, unsigned names_len, char* out, size_t cap);

/* Directory listing -> index (what 0x15d6cc / 0x15d6f0 hold). names = NUL separated, as ol_fs_list. Keeps *.xml only,
 * at most SPOONER_FILES_INDEX_MAX; shown = min(count, rows_fit). Returns the count kept. */
typedef struct SpoonerFilesIndex { unsigned count, dropped; char name[SPOONER_FILES_INDEX_MAX][MAP_XML_NAME + 52]; } SpoonerFilesIndex;
int spooner_files_index_build(SpoonerFilesIndex* idx, const char* names, unsigned names_len);

/* XML writer: needs ref (reference coords) and n placements. Returns bytes written (no NUL counted, one is added)
 * or a SpoonerFilesResult < 0. Floats use 9 significant digits, enough for a bit exact binary32 round trip. */
int spooner_files_write_xml(const float ref[3], const MapPlacement* p, unsigned n, char* out, size_t cap);
/* Live read of the roster -> placements. Inert: see SPOONER_FILES_BLOCKED_COLLECT. */
int spooner_files_collect(MapPlacement* out, unsigned cap, unsigned* n);
const char* spooner_files_blocker_name(int page);

#endif
