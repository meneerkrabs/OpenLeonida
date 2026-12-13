#ifndef OL_REPLAY_MORE_H
#define OL_REPLAY_MORE_H
/* Mission Replay, second layer (v0.6 p215/p216/p217): the replay queue, its state machine and the
 * decisions around it, transcribed from the v0.6 menu-ELF. Builds on mission_extra.h (lists, status,
 * call descriptors, address map). "v0.6 0x..." comments name a .text site of leonida06-menu.elf and are
 * checked by tools/v06_port.py --verify; "menu VMA" comments name data/bss or non-native addresses.
 *
 * Everything here is a pure model (RmState) or a read-only game lookup (fx_read*). Nothing issues a
 * native or writes game memory: the step functions return an RmAct (what v0.6 would call through
 * 0x63030 = mx_replay_call) and the caller decides. Open blockers are named in replay_more.c. */
#include <stdint.h>
#include "fx.h"
#include "mission_extra.h"

/* ---- natives (our fx_native address = v0.6 immediate + 0x400000) ---- */
#define RM_NATIVE_PLAYER_ID    0x707c550u /* v0.6 0x642d: PLAYER_ID, 0 slots                          */
#define RM_NATIVE_PLAYER_PROBE 0x707c8d0u /* v0.6 0x6449: 1 slot {player}; result == RM_PROBE_JASON    */
#define RM_PROBE_JASON         0x72b3ff4u /* cmpl at v0.6 0x6455 (a value, not an address)             */

/* ---- menu globals (menu VMA) ---- */
#define RM_G_ISSUED   0x118e3cu /* issue counter of the current queue entry                     */
#define RM_G_KEY      0x118e4cu /* mission key (stat key of the replayed record)               */
#define RM_G_STAMP    0x118e50u /* frame stamp of the last issue / state change                */
#define RM_G_FRAME    0x11a348u /* menu frame counter                                          */
#define RM_G_K0       0x118e58u /* 128-bit save key, low half (written by the 0x62e10 scan)    */
#define RM_G_K1       0x118e60u /* 128-bit save key, high half                                 */
#define RM_G_BACKUP   0x118e68u /* byte: a save-scan object exists for the key                 */
#define RM_G_COUNT    0x118e69u /* byte: queue length (<= RM_QUEUE_MAX)                        */
#define RM_G_CHARS    0x118e6au /* byte: character bits of the backup, bit 0 Jason, bit 1 Lucia */
#define RM_G_PARTNER  0x118eccu /* partner key                                                 */
#define RM_G_WORD0    0x118ed0u /* stat word +0x18 at start, -1 when completed                 */
#define RM_G_WORD1    0x118ed4u /* stat word +0x40 at start                                    */
#define RM_TBL_PARTNER 0xf9df0u /* 45 pairs {key, partner key}, sorted by key (menu .rodata)   */
#define RM_PARTNERS   45
#define RM_SAVE_VT    0xa50ee10u /* vtable compared at 0x62f48 (save-scan list entry)          */
#define RM_QUEUE_MAX  12        /* every push is guarded by count <= 0xb                       */
#define RM_FLAG_JASON 0x257e5bacu /* cmpl at 0x62f98 -> bit 0                                  */
#define RM_FLAG_LUCIA 0x2fe5af54u /* cmpl at 0x62f8b -> bit 1                                  */
#define RM_WAIT_ISSUE  0x1fu    /* frames before an issued step counts as refused (0x66ca, 0x3e17) */
#define RM_WAIT_STATE2 0xfu     /* state 2 polls every 0xf frames (0x3ec7)                     */
#define RM_WAIT_STATE3 0x1eu    /* state 3 polls every 0x1e frames (0x3e74)                    */
#define RM_WAIT_MARKER 0x1c3u   /* frames until "No marker yet" (0x6812)                       */
#define RM_REISSUE_MAX 4        /* undo re-issues while the issue counter < 4 (0x3e20)         */

enum { RM_S_IDLE = 0, RM_S_RUN = 1, RM_S_WAIT_MARKER = 2, RM_S_WAIT_DONE = 3, RM_S_UNDO = 4 };

typedef struct RmEntry {
    uint8_t kind;  /* byte +0x3c: 0/4 native arg 7, 1 save key, 2 flag, 3 story byte, 5 native arg 10 */
    uint8_t done;  /* byte +0x3d */
    uint32_t key;  /* +0x40 */
} RmEntry;

typedef struct RmState {
    int state;            /* 0x118e30 */
    int row;              /* 0x118e34 */
    int cursor;           /* 0x118e38 */
    int issued;           /* 0x118e3c */
    int record;           /* 0x118e44 */
    int shown;            /* 0x118e48 */
    uint32_t key;         /* 0x118e4c */
    uint32_t stamp;       /* 0x118e50 */
    uint64_t k[2];        /* 0x118e58 / 0x118e60 */
    int has_backup;       /* 0x118e68 */
    int count;            /* 0x118e69 */
    int chars;            /* 0x118e6a */
    uint32_t partner;     /* 0x118ecc */
    int32_t word0, word1; /* 0x118ed0 / 0x118ed4 */
    int msg;              /* index into rm_message(), -1 none (0x118ed8) */
    RmEntry e[RM_QUEUE_MAX];
} RmState;

/* what a step asks for: v0.6 calls 0x63030 (mx_replay_call) when do_call */
typedef struct RmAct {
    int do_call;   /* 1 = issue entry idx via 0x63030 */
    int idx;
    int flag;      /* 1 forward (0x40dd esi = 1), 0 undo (0x4001 esi = 0) */
    int log;       /* RM_L_* to write to menu.log, -1 none */
    int logarg;    /* row / idx argument of that line */
    int ended;     /* 0x62fae ran (state 4, cursor 0) */
} RmAct;

/* messages stored into [0x118ed8] */
enum { RM_M_FINISH_FIRST, RM_M_RESTORE_FIRST, RM_M_NOT_DONE, RM_M_NOT_REPLAYABLE, RM_M_NO_STORY,
       RM_M_RESTORED, RM_M_NOT_NOW, RM_M_HELD_BACK, RM_M_RELOAD, RM_M_REPLAYING, RM_M_COMPLETED,
       RM_M_OVER, RM_M_REFUSED, RM_M_INCOMPLETE, RM_M_NOT_EXACT, RM_M_JASON_ONLY, RM_M_LUCIA_ONLY,
       RM_M_MARKER, RM_M_NO_MARKER, RM_M_LOCKED, RM_M_TIME_OF_DAY, RM_M_COOLDOWN, RM_M_COUNT };
/* menu.log formats (v0.6 .rodata) */
enum { RM_L_ISSUE, RM_L_NOT_TAKEN, RM_L_END, RM_L_UNDO_STUCK, RM_L_NO_MARKER, RM_L_TOAST, RM_L_START,
       RM_L_TIME, RM_L_COUNT };
int rm_message_count(void);
const char* rm_message(int i);
const char* rm_log(int i);

/* ---- game-memory lookups (read-only) ---- */
uint64_t rm_key_hash(uint64_t k0, uint64_t k1);   /* 0x6330c */
int rm_flag_exists(uint64_t k0, uint64_t k1);     /* 0x632e4: table 0xb424d90, elem 8, 64-bit key */
int32_t rm_save_value(uint64_t k0, uint64_t k1);  /* 0x62fda: table 0xc754bb8 elem 0x10, 64-bit key; -1 missing */
uintptr_t rm_save_scan(uint32_t key, uint64_t k[2], uint8_t* chars); /* 0x62e10, container 0xc754770 */
uint32_t rm_partner(uint32_t key, int* found);    /* 0x63ad: menu table 0xf9df0 + stat word check by caller */
uintptr_t rm_story_object(uint32_t key);          /* 0x63412: table 0xb5424a0, object +0x158 */
int rm_marker_found(uint32_t key, uint32_t partner); /* 0x3eef..0x3fbd stat scan + 0x6277..0x14d2c partner fallback */

/* ---- decisions on plain values ---- */
int rm_is_jason(void);                            /* 0x642d + 0x6449: two fx_native calls */
int rm_character_gate(int chars, int jason);      /* -1 open, else RM_M_JASON_ONLY / RM_M_LUCIA_ONLY (0x6460, 0x14c49) */
int rm_time_window_ok(uint32_t lo, uint32_t hi, uint32_t now); /* 0x14b4d..0x14c2c */
int rm_reload_decision(int reload_flag, int state);            /* 0x3b4c..0x3b6a */
/* 0x3b6f..0x3c97: -1 = build the queue, else the RM_M_*. blocked = pause/loading/cutscene (r12). */
int rm_start_decision(int blocked, int state, int status, int32_t word);
/* 0x3bac..0x3bfd: RM_M_RESTORED (-> 62fae), RM_M_FINISH_FIRST, or -1 (nothing, state 0/4). */
int rm_restore_decision(int state, int has_backup, int32_t save_value);
/* 0x63114 kind predicate on values: stat word, story byte +0x12 (-1 no object), flag-table hit. */
int rm_ready_value(int kind, int32_t stat, int story_byte, int flag_hit);
int rm_entry_ready(const RmState* s, int idx);    /* same, reading the game */

/* ---- queue and state machine ---- */
void rm_init(RmState* s);
int rm_push(RmState* s, int kind, uint32_t key);  /* 0 when full */
/* One story key of a backup object of type 0xa50dd80 (0x14b73..0x14c12), resolved through 0x63412. */
typedef struct RmStory { uint32_t key; int exists; uint8_t b12, b13; } RmStory;
typedef struct RmBuild {
    int record;           /* [0x118e44] */
    uint32_t key;         /* done hash of the record (mx_status out) */
    int32_t stat;         /* 0x631b0(key) */
    int partner_found;    /* key present in table 0xf9df0 */
    uint32_t partner;
    int32_t partner_word; /* 0x631b0(partner), only read when partner_found */
    int backup;           /* 0x62e10 returned an object */
    int chars;            /* byte 0x118e6a */
    int jason;            /* player probe */
    int flag_exists;      /* 0x632e4 */
    int entry_found;      /* stat entry of key exists */
    int32_t w0, w1;       /* entry +0x18 / +0x40 */
    const RmStory* story; int nstory; /* backup-object story keys (cap 0x40), may be 0 */
    int has_window; uint32_t win_a, win_b, now; /* time-of-day window of an 0xa50dec0 object (0x14b4d), now = [0xe0ec6e0]; only this decision is modelled */
} RmBuild;
/* 0x63ad..0x6649 + 0x14926..0x14955. Returns the queue length, or -1 with s->msg = RM_M_* set and the
 * queue cleared (character gate, partner missing from the stat table, contact cooldown). The other
 * backup-object types (0xa50de20, 0xa50dec0, 0xa50f040, 0xa50ecd0) are blocker R-OBJ. */
int rm_build_queue(RmState* s, const RmBuild* b);
void rm_end(RmState* s, int msg);                 /* 0x62fae */
void rm_step_run(RmState* s, uint32_t frame, int ready, RmAct* a);        /* state 1, 0x3cfa */
/* marker = rm_marker_found(); ignored (treated 0) when a backup exists and save_value < 0 (0x3ee9 js). */
int rm_step_marker(RmState* s, uint32_t frame, int32_t save_value, int marker); /* state 2, 0x3ebb */
int rm_step_done(RmState* s, uint32_t frame, int32_t word, int32_t save_value); /* state 3, 0x3e66 */
typedef int (*RmReadyFn)(const RmState* s, int idx, void* ctx);
void rm_step_undo(RmState* s, uint32_t frame, RmReadyFn ready, void* ctx, int stat_found,
                  int32_t w0, int32_t w1, RmAct* a);                      /* state 4, 0x3d43 */

#endif
