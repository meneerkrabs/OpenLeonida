#ifndef OL_MISSION_EXTRA_H
#define OL_MISSION_EXTRA_H
/* Mission Replay (v0.6 p215/p216/p217): faithful transcription of the v0.6 menu-ELF paths.
 * Menu VMAs are quoted as "v0.6 0x..."; native handlers carry our fx_native address
 * (= v0.6 dispatcher address + 0x400000, see docs/v06-portproces.md). Game-memory reads
 * (statcontainer 0xc759118 etc.) are plain absolute addresses, NO bias, passed to fx_read*.
 *
 * Build status: lists, dynamic page build, status read and the replay call descriptors are
 * transcribed and host-tested. Anything that writes or starts a replay stays inert: see
 * MX_BLOCK_* and mx_replay_request(). */
#include <stdint.h>
#include "fx.h"
#include "mission_replay_data.h"

/* ---- pages (v0.6 page ids, page-count fn 0xa55be) ------------------------------------ */
#define MX_PAGE_MENU      0xd7u /* p215: 10 rows (0xa55c4 -> 0xa560b push 0xa)           */
#define MX_PAGE_LIST      0xd8u /* p216: chapter list, count = records of chapter [0x118e40] */
#define MX_PAGE_DETAIL    0xd9u /* p217: 8 rows (0xa55c6 -> 0xa5607 push 0x8)            */
#define MX_MENU_ROWS      10
#define MX_DETAIL_ROWS    8
#define MX_ROW_HASH       0x2dfb2f6au /* row hash of chapter + list rows (0xa0cba, 0xa12c0) */
#define MX_RESTORE_HASH   0xc9bcb24au /* row 8 hash (0xa1051)                              */
#define MX_RESTORE_ACTION 0x48        /* row 8: movabs 0x200480000 at 0xa102a: type 0, action 0x48, arg 2 */
#define MX_RESTORE_ARG    2

/* ---- natives (our fx_native addresses = v0.6 dispatcher address + BIAS) --------------- */
#define MX_NATIVE_KIND1   0x71cc990u /* v0.6 0x6307c  3 slots {[0x118e58],[0x118e60],flag} */
#define MX_NATIVE_KIND2   0x6f36ac0u /* v0.6 0x6308a  2 slots {key,flag}                 */
#define MX_NATIVE_OFF     0x6f36ea0u /* v0.6 0x340d   2 slots {key,7|10}, flag == 0 (kind 0/5) */
#define MX_NATIVE_ON      0x6f378f0u /* v0.6 0x630b6  2 slots {key,7|10}, flag != 0 (kind 0/5) */
#define MX_NATIVE_PLAYER_ID 0x707c550u /* v0.6 0x642d  0 slots (PLAYER_ID)                */
#define MX_NATIVE_PLAYER_PROBE 0x707c8d0u /* v0.6 0x6449  (_0x6BB683FC651CCE47) 1 slot {player}, result compared with MX_PROBE_MAGIC */
#define MX_PROBE_MAGIC 0x72b3ff4u /* cmpl at v0.6 0x6455 (not an address, no bias)    */
#define MX_NATIVE_BIAS    0x400000u

/* ---- game memory (absolute, read with fx_read*) ---------------------------------- */
#define MX_STATS_TABLE    0xc759118u /* menu VMA 0x631b6: statcontainer, elem 0xd0, 32-bit key */
#define MX_STATS_ELEM     0xd0u
#define MX_STATS_WORD     0x18u      /* entry+0x18 & 0x7fffffff (menu VMA 0x631d4)       */
#define MX_STORY_TABLE    0xb5424a0u /* menu VMA 0x6341d: story lookup, elem 0x10        */
#define MX_STORY_ELEM     0x10u
#define MX_SAVE_TABLE     0xc754bb8u /* menu VMA 0x62fe9: backup/save hash lookup, elem 0x10, 64-bit key */
#define MX_SAVE_SCAN      0xc754770u /* menu VMA 0x62e1a: save-scan container (62e10)    */
#define MX_FLAG_TABLE     0xb424d90u /* menu VMA 0x632f3: 0x632e4 existence probe, elem 8 */

/* ---- menu globals and tables (menu VMAs, documented, not game memory) ------------- */
#define MX_G_STATE        0x118e30u /* 0 idle, 1..4 replay state machine; 4 = failed (62fae) */
#define MX_G_ROW          0x118e34u /* replayed record index                            */
#define MX_G_QUEUE        0x118e38u /* queue cursor; entries at 0x118e30 + i*8 (+0x3c kind, +0x3d done, +0x40 key) */
#define MX_G_CHAPTER      0x118e40u /* selected chapter (set when entering page 0xd8, 0x4aab9) */
#define MX_G_RECORD       0x118e44u /* selected record (set at 0x4aadb, <0x6f)          */
#define MX_G_MSG          0x118ed8u /* status message pointer shown by the "Status" row (0xa1223) */
#define MX_STATUS_CACHE   0x13eaf0u /* 111 bytes, status code per record, refreshed every 0x1f ticks (0x3508..0x354b) */
#define MX_STATUS_REFRESH 0x1fu
#define MX_TBL_RECORDS    0xf9380u  /* 111 * 0x18 (mission_replay_data.c)               */
#define MX_TBL_FLAGS      0xf9090u  /* 145 bytes, per slot: 1 = skip (not a story slot) */
#define MX_TBL_HASHES     0xf9130u  /* 145 u32 stat keys, per slot                      */
#define MX_TBL_CHAPTERS   0xd1e10u  /* 7 pointers; index 0 = "Other missions"            */
#define MX_TBL_STATUS     0xd1dd0u  /* 7 pointers, status code -> text                  */
#define MX_SLOTS          145

/* status codes (0x62d07) */
enum { MX_ST_UNKNOWN = 0, MX_ST_NOT_REPLAYABLE = 1, MX_ST_NOT_DONE = 2, MX_ST_DONE = 3,
       MX_ST_SEVERAL = 4, MX_ST_REPLAY_ON = 5, MX_ST_LOCKED = 6 };

/* replay-call kinds (byte at queue entry +0x3c, switch at 0x63030) */
enum { MX_KIND_NATIVE = 0, MX_KIND_1 = 1, MX_KIND_2 = 2, MX_KIND_STORY = 3, MX_KIND_5 = 5 };

/* blockers that keep the replay/restore rows inert */
#define MX_BLOCK_NONE        0
#define MX_BLOCK_SAVE_KEY    1 /* kind 1 needs menu globals 0x118e58/0x118e60 (128-bit mission key); not in this port */
#define MX_BLOCK_STORY_WRITE 2 /* kind 3 flips byte +0x12 in a game story object; needs write + console proof */
#define MX_BLOCK_BACKUP      3 /* a replay needs a backed-up save and the 0x3bc8 -> 0x62fda preconditions */
#define MX_BLOCK_STATE       4 /* queue state machine 0x118e30..0x118e69 (0x3bc8) is not ported */

typedef struct MxCall {
    uint32_t handler; /* fx_native address (bias applied) */
    int slots;
    uint64_t args[3];
} MxCall;

/* One dynamic row of p215/p216, the part that comes from the ELF (labels resolve in the menu). */
typedef struct MxRow {
    uint8_t type;      /* 1 = page link, 5 = info                          */
    uint8_t page;      /* target page for type 1                           */
    int32_t arg;       /* chapter (p215) or record index (p216)            */
    const char* text;  /* chapter label (p215) or status text (p216)       */
    uint32_t hash;     /* label lookup hash: p215 -> 0, p216 -> hash1 of record (0xa0c65) */
    uint32_t row_hash; /* MX_ROW_HASH                                      */
} MxRow;

/* p215 rows 0..5 (0xa0737): arg = (row + 1) % 6 mapped through 0xd1e10; 6 for rows > 5 -> -1. */
int mx_chapter_arg(int row);
const char* mx_chapter_label(int arg);
int mx_menu_row(int row, MxRow* out);

/* p216 (0xa55be count, 0xa02d5 row loop): records of chapter, in table order. */
int mx_list_count(int chapter);
int mx_list_record(int chapter, int row);
int mx_list_row(int chapter, int row, int status_code, MxRow* out);
uint32_t mx_list_label_hash(int rec); /* hash1 (0xa0c65: rcx = 0xf9384 + 0x18*rec), NOT hash0 */

/* 0x631de lookup (swiss table: 16 ctrl bytes + 16 elements per group), 0 = not found. */
uintptr_t mx_table_find(uintptr_t table, uint32_t key, uint32_t elem, int key64);
/* 0x631b0: stat word of a key, -1 when missing. */
int32_t mx_stat_word(uint32_t key);
/* 0x62d07: status code of a record. replay_state/replay_row = menu globals 0x118e30/0x118e34.
 * done_hash (may be NULL) gets the hash of the first done slot. */
int mx_status(int rec, int replay_state, int replay_row, uint32_t* done_hash);
const char* mx_status_text(int code);
const char* mx_message(int index);
int mx_message_count(void);

/* Flat slot arrays 0xf9090 / 0xf9130. */
int mx_slot_flag(int slot);
uint32_t mx_slot_hash(int slot);

/* 0x63030 call builder: fills the dispatcher arguments, executes nothing. Returns 0 for
 * kind 3 (no native, story object byte), 1 otherwise. */
int mx_replay_call(int kind, int flag, uint32_t key, uint64_t key0, uint64_t key1, MxCall* out);
/* Inert: returns a MX_BLOCK_* code, never touches the game. */
int mx_replay_request(int rec);
int mx_restore_request(void);

#endif
