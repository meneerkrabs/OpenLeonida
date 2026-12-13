/* Mission Replay, second layer: queue, state machine and decisions. See replay_more.h for the address map.
 * Transcribed from the v0.6 menu-ELF (leonida06-menu.elf); site comments are .text addresses.
 *
 * Blockers (named, nothing invented):
 *   R-OBJ    The backup-object walk 0x149a0..0x14c40 switches on five vtable types of the save-scan object
 *            (0xa50dd80, 0xa50de20, 0xa50dec0, 0xa50f040, 0xa50ecd0). Only the first (a list of story keys, cap
 *            0x40, 0x14b73) is modelled (RmBuild.story); the other four read object layouts that have not been
 *            mapped (0x14ac7 and 0x14af9 call a 0x6349c lookup in tables 0xc7401a8 and 0xb4254e0).
 *   R-STORYW kind 3 flips byte +0x12 of a story object (0x63091..0x630a9). mx_replay_call reports it as "no
 *            native"; the write needs console proof, so the state machine only asks, it never writes.
 *   R-SAVE   The 128-bit save key (0x118e58/0x118e60) is produced by the 0x62e10 scan of container 0xc754770;
 *            rm_save_scan reads it, but nothing here backs up or restores a save (the "Back up your save
 *            first" row of v0.6 needs a game-side save write).
 *   R-UI     The rows (Replayed, Restore, Status) are drawn by the menu UI layer; the row records are in
 *            mission_extra.c. This file ends at the decisions that feed them.
 *   The 0x6277..0x67e3 marker fallback (story contact scan) and the 0x4022 stat-word pre-check are modelled
 *   as decisions; the contact scan itself is blocked by R-OBJ. */
#include "replay_more.h"

/* ---- strings (menu VMA in the comment) ---- */
static const char* const kMsg[RM_M_COUNT] = {
    "Finish or quit the mission first",        /* 0xe9ae5 */
    "Restore the replayed mission first",      /* 0xe7b42 */
    "Not done on this save",                   /* 0xd67a0 */
    "Not replayable (story setup)",            /* 0xe2c69 */
    "Not in this game's story table",          /* 0xe9b06 */
    "Restored",                                /* 0xdc85d */
    "Not now: pause, loading or a cutscene",   /* 0xe9abf */
    "Held back by the story now",              /* 0xe36b8 */
    "Restored (menu reload)",                  /* 0xe4c9f */
    "Replaying...",                            /* 0xd5d8d */
    "Replayed and completed",                  /* 0xdd2fe */
    "Replay over: marked done again",          /* 0xe6e98 */
    "The game refused a step: undone",         /* 0xdfbf4 */
    "Restore incomplete: see menu.log",        /* 0xdb47c */
    "Not exact: quit without saving, load your save", /* 0xdf10e */
    "Jason only: switch to Jason",             /* 0xdd315 */
    "Lucia only: switch to Lucia",             /* 0xe6318 */
    "Marker on the map: go there",             /* 0xe7af5 */
    "No marker yet: wait, or Restore",         /* 0xd6780 */
    "Not now: not unlocked yet",               /* 0xe6334 */
    "Not now: wrong in-game time of day",      /* 0xde748 */
    "Not now: the contact is on cooldown",     /* 0xdb49d */
};
static const char* const kLog[RM_L_COUNT] = {
    "mreplay %x row %d kind %d key %x %s",                           /* 0xd5d9a */
    "mreplay %x row %d not taken",                                   /* 0xd6764 */
    "mreplay %x end: %s (did %d) flags %x/%x state %d/%d",           /* 0xd5dbe */
    "mreplay %x undo row %d stuck",                                  /* 0xde72b */
    "mreplay %x no marker: status %d",                               /* 0xdf0ee */
    "Mission Replay: the mission's marker is on the map.",           /* 0xd7b93 */
    "mreplay %x grp %d flags %x id %d chars %d hub %x rows %d",      /* 0xe4cb6 */
    "mreplay time window %d..%d, now %d",                            /* 0xdd331 */
};
int rm_message_count(void) { return RM_M_COUNT; }
const char* rm_message(int i) { return (i >= 0 && i < RM_M_COUNT) ? kMsg[i] : ""; }
const char* rm_log(int i) { return (i >= 0 && i < RM_L_COUNT) ? kLog[i] : ""; }

/* Menu .rodata 0xf9df0: 45 {key, partner} pairs, sorted by key (searched linearly, 0x63c9..0x63da). */
static const uint32_t kPartner[RM_PARTNERS][2] = {
{0x030b538du,0x25dab739u},{0x07560abeu,0x7766a407u},{0x10a6af1bu,0x23901020u},{0x125aa80eu,0x9864a5fcu},{0x145c5b23u,0xb1b87b00u},{0x23bf8778u,0x25dab739u},{0x2625203au,0x33d5374fu},{0x2b2ca2c9u,0x88a512aeu},{0x2be94893u,0x28173bc2u},{0x2f494854u,0x4fdf20e8u},{0x360a9f27u,0x88a512aeu},{0x3ad0562cu,0x33d5374fu},{0x3d819159u,0x88a512aeu},{0x420623afu,0x4fdf20e8u},{0x489055b6u,0xe4458b5bu},{0x5184743fu,0x88a512aeu},{0x58ca4532u,0xe8e19f36u},{0x5cb7db5cu,0xbdcb784eu},{0x641c4974u,0x23901020u},{0x69342474u,0x4fdf20e8u},{0x6bf5fc36u,0x88a512aeu},{0x6c107a05u,0x88a512aeu},{0x6f300b0fu,0x88a512aeu},{0x6fb30a0fu,0xe4458b5bu},{0x71431e6fu,0xf3cca870u},{0x9b42c930u,0x25dab739u},{0xa4f1724du,0x4d228969u},{0xab5b5242u,0xbdcb784eu},{0xb68ccbecu,0x33d5374fu},{0xc78679a8u,0x667c948fu},{0xc943252bu,0x4fdf20e8u},{0xce6ef82cu,0xf3cca870u},{0xd1e3e73eu,0xf3cca870u},{0xd244cb70u,0xfab575e7u},{0xd3fdd3beu,0x667c948fu},{0xdd0de1f0u,0xe8e19f36u},{0xe0f59574u,0x25dab739u},{0xe3b184f3u,0xe4458b5bu},{0xe48c934au,0xfab575e7u},{0xe9816d77u,0x88a512aeu},{0xea21629bu,0x25dab739u},{0xee41dcf6u,0x697fac4fu},{0xef2899eau,0x33d5374fu},{0xf7fabd00u,0x263e0d6au},{0xff79e6ecu,0xf3cca870u}};

static int in_range(uint64_t p) { return !(p & 7u) && p >= 0x10000u && p < 0x800000000000ull; } /* 0x6343e.. */

/* ---- 0x6330c: 128 -> 64 bit key hash (murmur3-style mix, two rounds then the 0x21 fmix) ---- */
uint64_t rm_key_hash(uint64_t k0, uint64_t k1)
{
    const uint64_t c1 = 0x87c37b91114253d5ull, c2 = 0x88a129ea80000000ull;
    const uint64_t c3 = 0x4cf5ad432745937full, c4 = 0x4e8b26fe00000000ull, c5 = 0x193a2c9bf8000000ull;
    uint64_t rdx = k0, r8 = k1;
    uint64_t rsi = rdx * c1;
    rdx = rdx * c2;
    uint64_t r9 = c4 * r8;
    rsi = (rsi >> 0x21) | rdx;
    uint64_t r10 = c5 * rsi;
    uint64_t rdi = c3;
    rsi = rsi * rdi;
    rdi = rdi * r8;
    rdi >>= 0x1f; rsi >>= 0x25;
    rdi |= r9; rsi |= r10;
    uint64_t rax = c1 * rdi;
    rdi = c2 * rdi;
    uint64_t rdx2 = rsi * 5u + 0x52dce729u;
    rax >>= 0x21; rax |= rdi; rax += rdx2;
    rdx2 ^= 0x10;
    rax = rax * 5u + 0x38495ab5u;
    rax ^= 0x10;
    rdx2 += rax;
    rax += rdx2;
    uint64_t v[2] = { rdx2, rax };
    for (int i = 0; i < 2; ++i) {
        uint64_t x = v[i];
        x = (x >> 0x21) ^ x; x *= 0xff51afd7ed558ccdull;
        x = (x >> 0x21) ^ x; x *= 0xc4ceb9fe1a85ec53ull;
        x = (x >> 0x21) ^ x;
        v[i] = x;
    }
    return v[1] + v[0];
}


/* ---- 64-bit-key swiss lookup (0x631de with ecx != 0): hash bits come from the LOW 32 bits of the key ---- */
static uintptr_t find64(uintptr_t table, uint64_t key, uint32_t elem)
{
    uint32_t groups = fx_read32(table);
    uint64_t base = fx_read64(table + 8);
    if (groups == 0 || groups > 0x10001u || (groups & (groups - 1u)) || (base & 7u)
        || base < 0x10000u || base >= 0x800000000000ull) return 0;
    uint64_t stride = 16u + 16u * (uint64_t)elem;
    uint32_t lo = (uint32_t)key, g = (lo >> 7) & (groups - 1u);
    for (uint32_t n = 0; n < groups; ++n, ++g) {
        uint64_t grp = base + (uint64_t)(g & (groups - 1u)) * stride;
        int empty = 0;
        for (uint32_t i = 0; i < 16; ++i) {
            uint32_t ctrl = fx_read32(grp + i) & 0xffu;
            empty |= ctrl == 0x80u;
            if (ctrl != (lo & 0x7fu)) continue;
            if (fx_read64(grp + 16u + (uint64_t)i * elem) == key) return (uintptr_t)(grp + 16u + (uint64_t)i * elem);
        }
        if (empty) return 0;
    }
    return 0;
}

int rm_flag_exists(uint64_t k0, uint64_t k1) { return find64(MX_FLAG_TABLE, rm_key_hash(k0, k1), 8) != 0; } /* 0x632e4 */

int32_t rm_save_value(uint64_t k0, uint64_t k1)
{
    uintptr_t e = find64(MX_SAVE_TABLE, rm_key_hash(k0, k1), 0x10); /* 0x62fda */
    uint64_t p = e ? fx_read64(e + 8) : 0;
    return in_range(p) ? (int32_t)fx_read32(p) : -1;
}

uintptr_t rm_save_scan(uint32_t key, uint64_t k[2], uint8_t* chars)
{
    uint32_t groups = fx_read32(MX_SAVE_SCAN);       /* 0x62e1a */
    uint64_t base = fx_read64(MX_SAVE_SCAN + 8);
    *chars = 0;
    if (groups == 0 || groups > 0x10001u || (base & 7u) || base < 0x10000u || base >= 0x800000000000ull) return 0;
    for (uint32_t g = 0; g < groups; ++g) {          /* group stride 0x110: 16 ctrl bytes + 16 * 0x10 */
        uint64_t grp = base + (uint64_t)g * 0x110u;
        for (uint32_t i = 0; i < 16; ++i) {
            if (fx_read32(grp + i) & 0x80u) continue;
            uint64_t o = fx_read64(grp + 0x18u + (uint64_t)i * 0x10u);
            if (!in_range(o) || fx_read32(o + 0x10) != key) continue;
            k[0] = fx_read64(o); k[1] = fx_read64(o + 8);  /* vmovups (%rax) */
            uint64_t list = fx_read64(o + 0x80);
            if (!in_range(list)) return (uintptr_t)o;
            uint32_t n = fx_read32(o + 0x88) & 0xffffu;
            if (n > 0x20) n = 0x20;
            for (uint32_t j = 0; j < n; ++j) {
                uint64_t p = fx_read64(list + (uint64_t)j * 8);
                if (!in_range(p) || fx_read64(p) != RM_SAVE_VT) continue;
                uint64_t arr = fx_read64(p + 0x18);
                if (!in_range(arr)) continue;
                uint32_t cnt = fx_read32(p + 0x10);
                for (uint32_t t = 0; t < cnt && t < 8; ++t) {
                    uint32_t h = fx_read32(arr + (uint64_t)t * 8);
                    uint8_t f = h == RM_FLAG_LUCIA ? 2 : 0;
                    if (h == RM_FLAG_JASON) f = 1;
                    *chars |= f;
                }
            }
            return (uintptr_t)o;
        }
    }
    return 0;
}

uint32_t rm_partner(uint32_t key, int* found)
{
    for (int i = 0; i < RM_PARTNERS; ++i)
        if (kPartner[i][0] == key) { if (found) *found = 1; return kPartner[i][1]; }
    if (found) *found = 0;
    return 0;
}

uintptr_t rm_story_object(uint32_t key)
{
    uintptr_t e = mx_table_find(MX_STORY_TABLE, key, MX_STORY_ELEM, 0); /* 0x63412 */
    uint64_t o = e ? fx_read64(e + 8) : 0;
    uint64_t c = in_range(o) ? fx_read64(o + 0x158) : 0;
    if (!in_range(c) || fx_read64(c) != 0xa55c690u) return 0;
    return fx_read64(c + 0x20) == o ? (uintptr_t)c : 0;
}

int rm_marker_found(uint32_t key, uint32_t partner)
{
    uint32_t groups = fx_read32(MX_STATS_TABLE);     /* 0x3efb.. */
    uint64_t base = fx_read64(MX_STATS_TABLE + 8);
    if (groups == 0 || groups > 0x10001u || (base & 7u) || base < 0x10000u || base >= 0x800000000000ull) goto fallback;
    for (uint32_t g = 0; g < groups; ++g) {
        uint64_t grp = base + (uint64_t)g * 0xd10u;
        for (uint32_t i = 0; i < 16; ++i) {
            if (fx_read32(grp + i) & 0x80u) continue;
            uint64_t p = fx_read64(grp + 0x10u + (uint64_t)i * MX_STATS_ELEM + 0x58u);
            if (in_range(p) && fx_read32(p + 0x38) == key && fx_read32(p + 0x2c) != 0) return 1;
        }
    }
fallback: ;
    if (!partner) return 0;                          /* 0x6277 */
    uintptr_t e = mx_table_find(MX_STATS_TABLE, partner, MX_STATS_ELEM, 0);
    if (!e) return 0;
    uint64_t r14 = fx_read64(e + 0x58), rcx = fx_read64(e + 0xa0);
    if (!in_range(r14) || !fx_read32(r14 + 0x2c) || !in_range(rcx)) return 0;
    uint32_t n = fx_read32(e + 0x9c);                /* 0x14d2c: 0x28-byte records, cap 0x40 */
    if (n > 0x40) n = 0x40;
    for (uint32_t i = 0; i < n; ++i)
        if (fx_read32(rcx + (uint64_t)i * 0x28u + 0x20) == key) return 1;
    return 0;
}

/* ---- decisions ---- */
int rm_is_jason(void)
{
    uint64_t out[4] = {0, 0, 0, 0}, a[1];
    fx_native(RM_NATIVE_PLAYER_ID, 0, 0, out);                     /* 0x6436 */
    a[0] = out[0];
    out[0] = out[1] = out[2] = out[3] = 0;
    fx_native(RM_NATIVE_PLAYER_PROBE, a, 1, out);                  /* 0x644e */
    return (uint32_t)out[0] == RM_PROBE_JASON;
}

int rm_character_gate(int chars, int jason)
{
    if (!chars) return -1;                                          /* 0x6428 */
    if (chars & (jason ? 1 : 2)) return -1;                         /* 0x6455..0x6465: eax = 2 - jason */
    return chars == 1 ? RM_M_JASON_ONLY : RM_M_LUCIA_ONLY;          /* 0x14c49 */
}

int rm_time_window_ok(uint32_t a, uint32_t b, uint32_t now)
{
    if (a >= b) return now < b || a <= now;                         /* 0x14c17 */
    return !(a > now || now >= b);                                  /* 0x14b54, 0x14b5d */
}

int rm_reload_decision(int reload_flag, int state)
{
    return (reload_flag && (state & ~4) != 0) ? RM_M_RELOAD : -1;   /* 0x3b52..0x3b6a */
}

int rm_start_decision(int blocked, int state, int status, int32_t word)
{
    if (blocked) return RM_M_NOT_NOW;                               /* 0x3b7d, 0x3b82 */
    if (state != 0) return RM_M_RESTORE_FIRST;                      /* 0x3c3f..0x3c48 */
    if (status == MX_ST_DONE || status == MX_ST_SEVERAL) {          /* 0x3c65: (status - 5) in {-2,-1} */
        return (word & (int32_t)0x80000004) == 0 ? -1 : RM_M_HELD_BACK; /* 0x4032 */
    }
    if (status == MX_ST_NOT_REPLAYABLE) return RM_M_NO_STORY;       /* 0x3c7d cmove */
    if (status == MX_ST_LOCKED) return RM_M_NOT_REPLAYABLE;         /* 0x3c93 */
    return RM_M_NOT_DONE;
}

int rm_restore_decision(int state, int has_backup, int32_t save_value)
{
    if ((state & ~4) == 0) return -1;                               /* 0x3bac..0x3bb6 */
    if (has_backup && save_value > 0) return RM_M_FINISH_FIRST;     /* 0x3bbc..0x3bcf */
    return RM_M_RESTORED;                                           /* 0x3bec */
}

int rm_ready_value(int kind, int32_t stat, int story_byte, int flag_hit)
{
    if (kind == 3) return story_byte >= 0 && story_byte == 0;       /* 0x6315d..0x63175 */
    if (kind == 1) return flag_hit != 0;                            /* 0x6314e: tail to 0x632e4 */
    if (stat < 0) return 0;                                         /* 0x6317c */
    if (kind == 5) return !((stat >> 10) & 1);                      /* 0x63191: btl $0xa */
    if (kind == 2) return stat & 1;                                 /* 0x63188 */
    return !(stat & 0x80);                                          /* 0x6319c: testb %al,%al; setns */
}

int rm_entry_ready(const RmState* s, int idx)
{
    const RmEntry* e = &s->e[idx];
    int32_t st = 0;
    if ((e->kind | 2) != 3) st = mx_stat_word(e->key);              /* 0x63135 */
    int sb = -1;
    if (e->kind == 3) { uintptr_t o = rm_story_object(e->key); if (o) sb = fx_read32(o + 0x12) & 0xffu; }
    return rm_ready_value(e->kind, st, sb, e->kind == 1 ? rm_flag_exists(s->k[0], s->k[1]) : 0);
}

/* ---- queue ---- */
void rm_init(RmState* s)
{
    *s = (RmState){0};
    s->msg = -1;
}

int rm_push(RmState* s, int kind, uint32_t key)
{
    if (s->count > RM_QUEUE_MAX - 1) return 0;                      /* cmpq $0xb; ja */
    s->e[s->count].kind = (uint8_t)kind; s->e[s->count].done = 0; s->e[s->count].key = key;
    s->count++;
    return 1;
}

int rm_build_queue(RmState* s, const RmBuild* b)
{
    s->count = 0;                                                   /* 0x6484: movb $0,0x118e69 */
    s->msg = -1;
    if (b->partner_found && b->partner_word < 0) { s->msg = RM_M_NO_STORY; return -1; } /* 0x63ef, 0x14c77 */
    s->has_backup = b->backup;                                      /* 0x6419 */
    s->chars = b->chars;
    if (b->chars) {                                                 /* 0x6428 */
        int m = rm_character_gate(b->chars, b->jason);
        if (m >= 0) { s->msg = m; return -1; }
    }
    if (b->backup && !b->flag_exists) rm_push(s, MX_KIND_1, 0);     /* 0x6490..0x64c6: kind 1, key 0 */
    if (!(b->stat & 1)) rm_push(s, MX_KIND_2, b->key);              /* 0x64cb..0x6501 */
    if (b->partner_found && !(b->partner_word & 1)) rm_push(s, MX_KIND_2, b->partner); /* 0x6505..0x6548 */
    if (b->backup) {                                                /* 0x654c: object walk, type 0xa50dd80 only */
        if (b->has_window && !rm_time_window_ok(b->win_a, b->win_b, b->now)) {
            s->msg = RM_M_TIME_OF_DAY; s->count = 0; return -1;     /* 0x14c2c..0x21d22 */
        }
        for (int i = 0; b->story && i < b->nstory && i < 0x40; ++i) { /* 0x14bb2..0x14c15 */
            if (!b->story[i].exists) continue;
            if (b->story[i].b13 & 1) { s->msg = RM_M_COOLDOWN; s->count = 0; return -1; } /* 0x14bd9 */
            if (b->story[i].b12) rm_push(s, MX_KIND_STORY, b->story[i].key); /* 0x14be3 */
        }
    }
    rm_push(s, 4, b->key);                                          /* 0x6594: kind 4 */
    if ((b->stat >> 10) & 1) rm_push(s, MX_KIND_5, b->key);         /* 0x65c6: bit 10 of the stat word */
    s->key = b->key;                                                /* 0x6601 */
    s->partner = b->partner;
    s->row = b->record;                                             /* 0x661d */
    s->cursor = 0;
    s->word0 = b->entry_found ? b->w0 : 0;                          /* 0x663d / 0x14926 */
    s->word1 = b->entry_found ? b->w1 : 0;
    s->state = RM_S_RUN; s->msg = RM_M_REPLAYING;                   /* 0x1493c..0x14946 */
    return s->count;
}

void rm_end(RmState* s, int msg)
{
    s->state = RM_S_UNDO; s->cursor = 0; s->issued = 0; /* andq $0,0x118e38: cursor and issued */
    s->msg = msg; s->shown = s->row;                   /* 0x62fae */
}

static void clr(RmAct* a) { a->do_call = 0; a->idx = 0; a->flag = 0; a->log = -1; a->logarg = 0; a->ended = 0; }

void rm_step_run(RmState* s, uint32_t frame, int ready, RmAct* a)
{
    clr(a);
    int c = s->cursor;
    if (c >= s->count) { s->state = RM_S_WAIT_MARKER; s->stamp = frame; return; } /* 0x3d0b -> 0x4013 -> 0x40f5 */
    if (!s->issued) {                                               /* 0x3d11 -> 0x40dd */
        a->do_call = 1; a->idx = c; a->flag = 1; a->log = RM_L_ISSUE; a->logarg = c;
        s->issued = 1; s->stamp = frame; return;
    }
    if (ready) { s->e[c].done = 1; s->cursor++; s->issued = 0; return; } /* 0x3d38, 0x3fec */
    if (frame - s->stamp < RM_WAIT_ISSUE) return;                   /* 0x66be..0x66cd */
    a->log = RM_L_NOT_TAKEN; a->logarg = c; a->ended = 1;
    rm_end(s, RM_M_REFUSED);                                        /* 0x66ea -> 0x92bc */
}

int rm_step_marker(RmState* s, uint32_t frame, int32_t save_value, int marker)
{
    if ((frame - s->stamp) % RM_WAIT_STATE2) return -1;             /* 0x3ec7 */
    int none = (s->has_backup && save_value < 0) ? 1 : !marker;     /* 0x3ee9 js 0x6806 */
    if (!none) { s->msg = RM_M_MARKER; s->state = RM_S_WAIT_DONE; s->issued = 0; return RM_M_MARKER; } /* 0x14d5b, 0x14d80 */
    if (frame - s->stamp < RM_WAIT_MARKER) return -1;               /* 0x6812 */
    s->msg = RM_M_NO_MARKER; s->state = RM_S_WAIT_DONE; s->issued = 0; /* 0x6821 */
    return RM_M_NO_MARKER;
}

int rm_step_done(RmState* s, uint32_t frame, int32_t word, int32_t save_value)
{
    if ((frame - s->stamp) % RM_WAIT_STATE3) return -1;             /* 0x3e74 */
    if (s->has_backup && save_value > 0) { s->issued = 1; return -1; } /* 0x3e9f..0x3eac */
    int done = (word & (int32_t)0x80000080) == 0x80;                /* 0x40a4 */
    if (!done && !s->issued) return -1;                             /* 0x40b4 */
    if (!done) { rm_end(s, RM_M_OVER); return RM_M_OVER; }          /* 0x92b5 */
    s->word0 = -1;                                                  /* 0x40ca */
    rm_end(s, RM_M_COMPLETED);
    return RM_M_COMPLETED;
}

void rm_step_undo(RmState* s, uint32_t frame, RmReadyFn ready, void* ctx, int stat_found,
                  int32_t w0, int32_t w1, RmAct* a)
{
    clr(a);
    int c = s->cursor, idx = s->count - c - 1;                      /* 0x3d43..0x3d61 */
    while (c < s->count && !s->e[idx].done) { c++; idx--; s->cursor = c; } /* 0x3d6c..0x3d82 */
    if (c >= s->count) {                                            /* 0x3d84 */
        int msg = s->msg;
        if (stat_found && s->word0 != -1 && (((w0 ^ s->word0) | (w1 ^ s->word1)) != 0)) msg = RM_M_NOT_EXACT;
        a->log = RM_L_END; a->logarg = s->count;
        s->state = RM_S_IDLE; s->count = 0; s->msg = msg;           /* 0x4072, 0x4079, 0x4080 */
        return;
    }
    if (!ready(s, idx, ctx)) { s->e[idx].done = 0; s->cursor++; s->issued = 0; return; } /* 0x3fe6 */
    if (s->issued != 0) {                                           /* 0x3dfd..0x3e23 */
        if (frame - s->stamp < RM_WAIT_ISSUE) return;               /* 0x3e1a */
        if (s->issued >= RM_REISSUE_MAX) goto stuck;                /* 0x3e20 jl 0x3ffe */
    }
    a->do_call = 1; a->idx = idx; a->flag = 0; a->log = RM_L_ISSUE; a->logarg = idx; /* 0x4001: esi = 0 */
    s->issued++; s->stamp = frame; return;                          /* 0x4008, 0x40f5 */
stuck:
    a->log = RM_L_UNDO_STUCK; a->logarg = idx;                      /* 0x3e3b */
    s->e[idx].done = 0; s->cursor++; s->issued = 0; s->msg = RM_M_INCOMPLETE; /* 0x3e40..0x3e5a */
}
