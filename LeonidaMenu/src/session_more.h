#ifndef OL_SESSION_MORE_H
#define OL_SESSION_MORE_H
/* Session options (v0.6 page 67), second layer: the decisions and flag words that session_overlay.h does not
 * have yet, read from the v0.6 menu-ELF (leonida06-menu.elf). Builds on session_overlay.h (row table, role,
 * radius, name tag, status bar, debug overlay). "v0.6 0x..." = .text site checked by tools/v06_port.py
 * --verify (natives carry our fx_native address = v0.6 immediate + 0x400000); other addresses are menu
 * VMAs (data/bss). Pure functions: nothing here calls the game or writes memory. */
#include <stdint.h>
#include "fx.h"
#include "session_overlay.h"

/* ---- natives of the shared-world tick 0x17ee34 (roles not named in native_handlers.tsv) ---- */
#define SM_NATIVE_POP_QUERY 0x6f1b410u /* v0.6 0x7f37a: 0 slots, result [0] > 0 feeds word 0x178d90 */
#define SM_NATIVE_POP_PAIR  0x6fb9b40u /* v0.6 0x7f317: 2 slots {-0x130(%rbp) 16 bytes, ...}, every 0x1e frames */

/* ---- words (menu VMA) ---- */
#define SM_W_HOST        0x119474u /* Host the world toggle                                  */
#define SM_W_SYNC_AREA   0x119478u /* Sync area toggle                                       */
#define SM_W_POP_RADIUS  0x119facu /* population radius (m): < 30 -> 30, > 200 -> 200         */
#define SM_W_FLAGS_IN    0x119fa4u /* nonzero -> bit 0 of the sync flags word                  */
#define SM_W_FF          0x16282cu /* Friendly fire toggle, copied to 0x162830 at 0x3da85      */
#define SM_W_FF_LIVE     0x162830u /* copy read by the damage consumers                        */
#define SM_W_ROLE        0x162834u /* world role 0 none / 1 host / 2 guest (session_overlay so_role) */
#define SM_W_ENGINE      0x162c90u /* sync engine: 0 off, 1 on                                  */
#define SM_W_ROLE2       0x178d80u /* role seen by the tick (0x7f177)                          */
#define SM_W_OUT         0x178d84u /* out-of-range flag                                        */
#define SM_W_FLAGS_OUT   0x16f8a0u /* sync flags word (0x7f972)                                */
#define SM_W_DMG_BYTE    0x16e817u /* damage flag byte (0x8a660)                               */
#define SM_POP_MIN       30        /* cmpl $0x1e at 0x7f191, float 30.0 at .rodata 0xd3798       */
#define SM_POP_MAX       200       /* cmpl $0xc8 at 0x7f349, float 200.0 at .rodata 0xd38d4      */
#define SM_POP_SCALE     1.4f      /* .rodata 0xd395c, x radius                                */
#define SM_POP_TICK      0x1eu     /* 0x7f2ed: pop query every 0x1e frames                      */
#define SM_POP_LOG       0x12cu    /* 0x7f417: log line every 0x12c frames                       */

enum { SM_ROLE_NONE = 0, SM_ROLE_HOST = 1, SM_ROLE_GUEST = 2 };

/* Host the world / Sync area (0x7ef02..0x7ef26): "sync area on (world role %d)" is logged once when
 * toggle, engine, [0x162c98] != 0, [0x162c9c] == 0 and bit 0 of [0x162860] are all set. */
int sm_sync_area_gate(int toggle, int engine, uint32_t w98, uint32_t w9c, uint32_t w860);
/* Sync flags word 0x16f8a0 (0x7f931..0x7f972): bit0 = in != 0, bit1 = role 1, bit2 = role 2, bit3 = out,
 * bits 8.. = u16 at 0x17aac4. */
uint32_t sm_sync_flags(uint32_t in_word, int role, int out, uint16_t extra);
/* Population radius (0x7f177..0x7f45b), role 1: 30 below 30, 200 above 200, else the value; then x1.4 (0x7f460). */
float sm_pop_radius(int32_t v);
float sm_pop_radius_scaled(int32_t v);
/* Shared world radius: the 0x827be row word, 100..1000 step 50 (g_soRows[2]); clamp used by the menu UI. */
int32_t sm_radius_clamp(int32_t v);

/* Friendly fire consumers of the live copy 0x162830. */
/* 0x8a64a..0x8a660: byte 0x16e817 = (ff != 0) << 2 | ((r & 1) << 1 stays in bit 1) | bit0; a = bit0 source, b = bit1 source. */
uint8_t sm_ff_damage_byte(int ff, int a, int b);
/* 0x7a9f4..0x7aa2f: damage gate: ff != 0, [0x16a8a8] == 0, flag 0x4 of -0x150(%rbp), [0x168364] == 0. */
int sm_ff_gate(int ff, uint32_t w16a8a8, uint32_t flags, uint32_t w168364);
/* 0x8d896..0x8d8c5: "mp life: peer hit %d hp ignored (ff %d)" is logged when ff == 0, or (u16)(id - 0x191) < 0xfe70,
 * or the last log (word 0x16837c) is at most 1 frame old. Returns 1 = log it. */
int sm_ff_ignore_log(int ff, uint16_t id, uint32_t frame, uint32_t last_frame);

/* Sync engine (0x3c464..0x3c49a): set once by a session link. Returns the new engine word; *log = 1 when
 * "mp onl: co-op on (session %x)" is written (and byte +0x1cd of the link object set). */
int sm_engine_adopt(int engine, int have_link, int* log);

/* Name tag / status bar / debug overlay: thin wrappers over session_overlay so the 8 rows have one table. */
typedef struct SmRow {
    const char* row;
    uint32_t word;
    uint32_t sites[4]; /* v0.6 .text sites that read the word (0 = unused) */
} SmRow;
extern const SmRow g_smRows[8];
const SmRow* sm_row(const char* label);

#endif
