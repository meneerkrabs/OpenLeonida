#ifndef OL_REPLAY_MORE_H
#define OL_REPLAY_MORE_H
/* Mission Replay, second layer (v0.6 p215/p216/p217): the replay queue, its state machine and the
 * decisions around it, transcribed from the v0.6 menu-ELF. Builds on mission_extra.h (lists, status,
 * call descriptors, address map). "v0.6 0x..." comments name a .text site of leonida06-menu.elf and are
 * checked by tools/v06_port.py --verify; "menu VMA" comments name data/bss or non-native addresses.
 *
 * Everything here is a pure model (RmState) or a read-only game lookup (fx_read*). Nothing issues a
 * native or writes game memory by itself: rm_* step functions return an RmAct (what v0.6 would call)
 * and the caller decides. Blockers that stay open are named in replay_more.c (R-OBJ, R-STORYW, R-UI). */
#include <stdint.h>
#include "fx.h"
#include "mission_extra.h"

/* ---- natives (our fx_native address = v0.6 immediate + 0x400000) ---- */
#define RM_NATIVE_PLAYER_ID    0x707c550u /* v0.6 0x642d: PLAYER_ID, 0 slots                          */
#define RM_NATIVE_PLAYER_PROBE 0x707c8d0u /* v0.6 0x6449: 1 slot {player}; result == RM_PROBE_JASON    */
#define RM_PROBE_JASON         0x72b3ff4u /* cmpl at v0.6 0x6455 (not an address)                      */

/* ---- menu globals (menu VMA) ---- */
#define RM_G_FLAG_ISSUED  0x118e3cu /* 1 once the current queue entry was issued                   */
#define RM_G_KEY          0x118e4cu /* mission key (stat key of the replayed record)               */
#define RM_G_STAMP        0x118e50u /* frame stamp of the last issue/state change (0x11a348 = frame) */
#define RM_G_FRAME        0x11a348u /* menu frame counter                                          */
#define RM_G_K0           0x118e58u /* 128-bit mission key, low half  (save-scan result, 0x62e10)   */
#define RM_G_K1           0x118e60u /* 128-bit mission key, high half                              */
#define RM_G_HAS_BACKUP   0x118e68u /* byte: a backed-up save entry exists for the key             */
#define RM_G_COUNT        0x118e69u /* byte: queue length (max RM_QUEUE_MAX)                       */
#define RM_G_CHARS        0x118e6au /* byte: characters present in the backup, bit0 Jason, bit1 Lucia */
#define RM_G_PARTNER      0x118eccu /* partner key (0x63ad pair table), 0 when none                */
#define RM_G_WORD0        0x118ed0u /* stat word +0x18 at start, -1 when unknown                   */
#define RM_G_WORD1        0x118ed4u /* stat word +0x40 at start                                    */
#define RM_TBL_PARTNER    0xf9df0u  /* 45 pairs {key, partner key}, sorted by key (menu .rodata)   */
#define RM_PARTNERS       45
#define RM_SAVE_VT        0xa50ee10u /* vtable at 0x62f48: save-scan list entry                    */
#define RM_QUEUE_MAX      12        /* v0.6 checks the length <= 0xb before every push             */
#define RM_FLAG_JASON     0x257e5bacu /* cmpl at 0x62f98 -> bit 0                                  */
#define RM_FLAG_LUCIA     0x2fe5af54u /* cmpl at 0x62f8b -> bit 1                                  */
#define RM_WAIT_ISSUE     0x1fu     /* frames to wait for 0x63114 after an issue (0x66ca, 0x3e17)  */
#define RM_WAIT_STATE2    0xfu      /* state 2 polls every 0xf frames (0x3ec7)                     */
#define RM_WAIT_STATE3    0x1eu     /* state 3 polls every 0x1e frames (0x3e74)                    */
#define RM_WAIT_MARKER    0x1c3u    /* "No marker yet" after 0x1c3 frames (0x6812)                 */
#define RM_REISSUE_MAX    4         /* undo: re-issue while the issue counter < 4 (0x3e20)         */

/* replay states (word 0x118e30) */
enum { RM_S_IDLE = 0, RM_S_RUN = 1, RM_S_WAIT_MARKER = 2, RM_S_WAIT_DONE = 3, RM_S_UNDO = 4 };

typedef struct RmEntry {
    uint8_t kind;  /* byte +0x3c: MX_KIND_*  (0 native-off/on, 1 save, 2 flag, 3 story, 4 end, 5 native-10) */
    uint8_t done;  /* byte +0x3d */
    uint32_t key;  /* +0x40 */
} RmEntry;

typedef struct RmState {
    int state;          /* 0x118e30 */
    int row;            /* 0x118e34 */
    int cursor;         /* 0x118e38 */
    int issued;         /* 0x118e3c: number of issues of the current entry */
    int record;         /* 0x118e44 */
    int shown;          /* 0x118e48 */
    uint32_t key;       /* 0x118e4c */
    uint32_t stamp;     /* 0x118e50 */
    uint32_t partner;   /* 0x118ecc */
    int32_t word0, word1; /* 0x118ed0 / 0x118ed4 */
    int has_backup;     /* 0x118e68 */
    int chars;          /* 0x118e6a */
    int count;          /* 0x118e69 */
    int msg;            /* index into rm_message(), -1 none (0x118ed8) */
    RmEntry e[RM_QUEUE_MAX];
} RmState;

/* what a step wants done: v0.6 calls 0x63030 (mx_replay_call) for do_call */
typedef struct RmAct {
    int do_call;    /* 1 = issue entry idx with flag via 0x63030 */
    int idx;
    int flag;       /* 1 forward, 0 undo (0x40dd: esi = 1; 0x4001: esi = 0) */
    int log;        /* index into rm_log(), -1 none */
    int ended;      /* 0x62fae ran: state 4, cursor 0 */
    int idle;       /* state set to 0 (undo finished) */
} RmAct;

/* messages stored into [0x118ed8] (VMA in the table) and log formats */
int rm_message_count(void);
const char* rm_message(int i);
const char* rm_log(int i);
enum { RM_M_FINISH_FIRST, RM_M_RESTORE_FIRST, RM_M_NOT_DONE, RM_M_NOT_REPLAYABLE, RM_M_NO_STORY,
       RM_M_RESTORED, RM_M_NOT_NOW, RM_M_HELD_BACK, RM_M_RELOAD, RM_M_REPLAYING, RM_M_COMPLETED,
       RM_M_OVER, RM_M_REFUSED, RM_M_INCOMPLETE, RM_M_NOT_EXACT, RM_M_JASON_ONLY, RM_M_LUCIA_ONLY,
       RM_M_MARKER, RM_M_NO_MARKER };

/* 0x6330c: hash of the 128-bit key (0x118e58/0x118e60) used as 64-bit key of the 0x632e4 flag table. */
uint64_t rm_key_hash(uint64_t k0, uint64_t k1);
/* 0x632e4: existence probe in the flag table 0xb424d90 (elem 8). */
int rm_flag_exists(uint64_t k0, uint64_t k1);
/* 0x62fda: backup byte of the key hash in table 0xc754bb8 (elem 0x10, 64-bit key); -1 when missing. */
int32_t rm_save_value(uint64_t k0, uint64_t k1);
/* 0x62e10: save scan of the container 0xc754770 for a key: returns the scan object (0 = none), copies
 * its 128 key bits to k[2] and ORs the character bits (RM_FLAG_*) into *chars. */
uintptr_t rm_save_scan(uint32_t key, uint64_t k[2], uint8_t* chars);
/* 0x63ad: partner key of a key (pair table 0xf9df0), 0 and *found = 0 when absent. */
uint32_t rm_partner(uint32_t key, int* found);
/* 0x63412: story object of a key (table 0xb5424a0), 0 = none. */
uintptr_t rm_story_object(uint32_t key);
/* 0x63114: is the issued entry satisfied? Reads game memory through the stat/story/flag tables. */
int rm_entry_ready(const RmState* s, int idx);
/* 0x3eef..0x3fbd: a stat entry of the key with a marker (+0x2c != 0, +0x38 == key) exists. */
int rm_marker_found(uint32_t key);

/* queue: push (0x6529 pattern: ja when length > 0xb). Returns 0 when full. */
void rm_init(RmState* s);
int rm_push(RmState* s, int kind, uint32_t key);

/* 0x6449: character gate. chars = byte 0x118e6a, jason = probe result == RM_PROBE_JASON.
 * Returns -1 when the replay may start, else RM_M_JASON_ONLY / RM_M_LUCIA_ONLY (0x14c49). */
int rm_character_gate(int chars, int jason);
/* 0x3b6f..0x3c97: the "start replay" decision for a status code (0x62d07).
 * state = current replay state, blocked = r12 (pause, loading or cutscene), word = stat word of the done
 * hash (631b0). Returns -1 = build the queue, else the RM_M_* message. */
int rm_start_decision(int blocked, int state, int status, int32_t word);
/* 0x3bac..0x3bfd: the "restore" decision. Returns RM_M_RESTORED (-> state 4, 62fae),
 * RM_M_FINISH_FIRST (backup byte > 0), or -1 when idle/undo already (nothing). */
int rm_restore_decision(int state, int has_backup, int32_t save_value);

/* 0x63ad..0x6661 (without the backup-object walk, R-OBJ): builds the queue for key.
 * stat = stat word of key (0xe0(%rsp)), partner_word = stat word of the partner, partner_found = pair
 * found, backup = rm_save_scan() != 0, flag_exists = rm_flag_exists(). Sets the globals the way
 * 0x6601..0x6649 does; returns the queue length. */
int rm_build_queue(RmState* s, int row, uint32_t key, int32_t stat, int partner_found, uint32_t partner,
                   int32_t partner_word, int backup, int chars, int flag_exists);

/* state 1 (0x3cfa): step the queue forward. ready = rm_entry_ready() of the issued entry. */
void rm_step_run(RmState* s, uint32_t frame, int ready, RmAct* a);
/* state 3 (0x3e66 / 0x40a4): every RM_WAIT_STATE3 frames. word = stat word of the key, save_value =
 * rm_save_value() (only read when has_backup). Returns RM_M_COMPLETED, RM_M_OVER or -1. */
int rm_step_done(RmState* s, uint32_t frame, int32_t word, int32_t save_value);
/* state 2 (0x3ebb): every RM_WAIT_STATE2 frames. Returns RM_M_MARKER (-> state 3), RM_M_NO_MARKER
 * (0x6821 after RM_WAIT_MARKER frames) or -1. */
int rm_step_marker(RmState* s, uint32_t frame, int32_t save_value, int marker);
/* state 4 (0x3d43..0x3ffe): undo, walks the queue from the back. ready = rm_entry_ready() for the
 * entry the walk stopped at; stat_found/w0/w1 = final comparison against 0x118ed0/0x118ed4 (0x3d84). */
void rm_step_undo(RmState* s, uint32_t frame, int ready, int stat_found, int32_t w0, int32_t w1, RmAct* a);

/* 0x62fae: end: state 4, cursor 0, message, shown = row. */
void rm_end(RmState* s, int msg);

#endif
