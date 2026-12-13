/* Weapon Menu (v0.6 p46) > Crosshair > "Crosshair style", game side. See xhair_style.h.
 *
 * EVIDENCE. leonida06-menu.elf (sha256 3c08933d...fb1e76). The crosshair block is .text 0x20b67..0x20d11 of
 * the v0.6 per-frame function (0x50..0x2355f, not decompiled: read with llvm-objdump) plus the helpers it
 * calls: FUN_0019f081 (.text 0x9f081), FUN_00168501 (.text 0x68501) and the wrappers FUN_0015c18a
 * (.text 0x5c18a) and FUN_0015c598 (.text 0x5c598). Natives go through the dispatcher with the image offset,
 * so runtime handler = immediate + 0x400000. The row (parity/v06/row-metadata.json, page 46 row 15): choice,
 * value word 0x184a04 = g_weapon.crosshairStyle, min 0, max 10, names at 0xc4000.
 *
 * What v0.6 does, in its own order:
 *   0x20b67  style = word 0x184a04, owned = word 0x184a08. Both zero: no crosshair word is touched. v0.6 then
 *            only tests the request words 0x11a088 | 0x15830c of the block after this one (0x20b82; 0x15830c is
 *            set by Inventory action 7 at 0x18f63): zero jumps to 0x20d51, otherwise the player lookup of 0x20b94
 *            runs once and 0x20bd5 leaves to 0x20d16, because the same "style or owned" test fails.
 *   0x20b94  bit 0 of state word 0x11a360 set (no game): "no player". Otherwise FUN_0015c598: PLAYER_PED_ID
 *            and, for a non-zero handle, GET_ENTITY_COORDS into a scratch this block never reads again.
 *   0x20bc0  the test of 0x20b67 once more (orb, cmpb $1): a style is chosen or an entry is owned.
 *   0x20bdb  index = style for 1..10, otherwise 0. value = .rodata 0x1024e0[index].
 *   0x20c0b  full pass when frame % 10 == 0, otherwise only when value differs from word 0x184a14.
 *   0x20c27  held = 0 without a player or for index 0; otherwise FUN_0015c18a (native, 5 slots).
 *   0x20c4d  an entry is owned and the weapon or the value changed: FUN_0019f081(saved weapon) has to return
 *            that entry again and its +0x254 has to hold our value (0x20c78), then +0x254 and +0x258 get the
 *            saved words 0x184a18/0x184a1c back (0x20c8e, 0x20c9c). Ownership is dropped either way (0x20ca4).
 *            Same weapon and same value: done (0x20c64), the entry is not read again.
 *   0x20cb3  index 0 ("Game") ends here: restored, never written.
 *   0x20cbb  FUN_0019f081(held); 0: done. Otherwise words 0x184a08/0x184a10/0x184a14 are filled, the two
 *            fields are saved (0x20ce7, 0x20cf3) and both are written with the value: +0x258 first (0x20d01),
 *            then +0x254 (0x20d08).
 *   0x20d11  "r46w crosshair: weapon %x style %x (was %x / %x)" to the v0.6 menu log.
 *
 * FUN_00168501(weapon): key = the +0x08 word of the weapon in the v0.6 list (.rodata 0xef550, 0x6f entries of
 * 0x1c, the last match wins). key 0: 0. Then the game function 0x1ed7be0(weapon), a pointer test on each hop,
 * record +0x28 -> owner +0x10 -> entry, and the entry is only accepted when its +0x08 equals the key.
 * FUN_0019f081(weapon): 0 for weapon 0, else *(FUN_00168501(weapon) + 0x10).
 *
 * Deviations from v0.6, all listed:
 *   - with nothing chosen and nothing owned the module returns before the player lookup; v0.6 may still look the
 *     player up there, but only for the words of the next block (0x20b82), which is not part of this row.
 *   - the player comes from fx_player(): PLAYER_PED_ID, the same test FUN_0015c598 makes. The extra
 *     GET_ENTITY_COORDS of that wrapper fills a scratch the crosshair block never reads and is not repeated.
 *   - v0.6 skips the player lookup when its state word 0x11a360 has bit 0 set; here fx_player() returns no
 *     player instead, which leads to the same held = 0.
 *   - the log line and the frame word 0x11a348 are not reachable through fx.h: no log, and frame is the
 *     caller's counter.
 *   - the pointer test is spelled as the range it stands for (see pointer_ok).
 * Nothing else is added: an owned entry is not read again while the weapon and the value stay the same
 * (0x20c21, 0x20c64). Cost per tick while a style is chosen: one PLAYER_PED_ID, plus the held-weapon native on
 * every tenth tick. */
#include "xhair_style.h"
#include "fx.h"
#include "weapon_effects.h" /* kWeaponList: the v0.6 list, key at +0x08 */
#include "weapon_menu.h"    /* g_weapon.crosshairStyle */

/* FUN_0015c18a (.text 0x5c18a): 5 slots {ped0, ped1, &hash_out, 0, 0}; the held-weapon hash is written through
 * slot 2 (movq %rbx, 0x10(%rsi)) and returned in eax (mov eax,[rbx]). tsv: 0x717d7e0 _0x465FE2ABC5781BB4,
 * shapes.json: native, 5 slots, result. */
#define H_HELD_WEAPON 0x717d7e0u /* v0.6 0x5c1c2 */
/* FUN_00168501 .text 0x6852e: `movl $0x1ed7be0, %eax; callq *%rax` with EDI still the weapon hash. An ordinary
 * game function (the record of an asset name hash, 0 when unknown), called as is: no 0x400000 bias. */
#define A_ASSET_LOOKUP 0x1ed7be0u /* v0.6 .text 0x6852e */

enum {
    XH_RECHECK = 10,      /* .text 0x20c11: pushq $0xa; popq %rcx; divl %ecx: full pass every tenth frame */
    XH_OFF_LIST_KEY = 8,  /* .text 0x6851b/0x68521: the list key is the word at +0x08 of an entry */
    XH_OFF_LINK = 0x28,   /* .text 0x68563: movq 0x28(%rax), %rdx: record -> owner */
    XH_OFF_ENTRY = 0x10,  /* .text 0x68589 and 0x9f093: movq 0x10(..), ..: owner -> entry */
    XH_OFF_KEY = 8,       /* .text 0x685a7: cmpl %ebx, 0x8(%rsi): the entry's own key */
    XH_OFF_A = 0x254,     /* read at 0x20c78/0x20ce7, written at 0x20c8e/0x20d08 */
    XH_OFF_B = 0x258,     /* read at 0x20cf3, written at 0x20c9c/0x20d01 */
};

/* v0.6 .rodata 0x1024e0 (.text 0x20bfb/0x20c07: leaq 0xe18de(%rip), %rax; movl (%rax,%r13,4), %r14d), index =
 * the row choice. "Game" is 0: nothing is written and an owned entry is restored. Each other word is the
 * Jenkins hash of the choice name in small letters (none, dot, simple, pistol, auto, shotgun, sniper,
 * rocket_launcher, grenade_launcher, center). */
const uint32_t kXhairStyleHash[XHAIR_STYLE_COUNT] = {
    0x0u,        /* 0 Game */
    0x1d632ba1u, /* 1 None */
    0x113fffbeu, /* 2 Dot */
    0xaa2b639bu, /* 3 Simple */
    0x797ef586u, /* 4 Pistol */
    0xb56e9e7au, /* 5 Auto */
    0xb4868845u, /* 6 Shotgun */
    0x94638209u, /* 7 Sniper */
    0xbc47d58au, /* 8 Rocket launcher */
    0x1937ef50u, /* 9 Grenade launcher */
    0x9a6411e7u, /* 10 Centre dot */
};

/* The five words the block keeps between frames. */
typedef struct XhairState {
    uintptr_t owned; /* 0x184a08: the entry whose two fields were overwritten, 0 = none */
    uint32_t weapon; /* 0x184a10: the held-weapon hash it was claimed for */
    uint32_t value;  /* 0x184a14: the style hash written */
    uint32_t savedA; /* 0x184a18: entry +0x254 before the claim */
    uint32_t savedB; /* 0x184a1c: entry +0x258 before the claim */
} XhairState;

static XhairState s_state;

/* FUN_0015c18a */
static uint32_t held_weapon(FxEntity ped)
{
    uint32_t hash = 0;
    uint64_t out[4] = {0, 0, 0, 0};
    uint64_t a[5] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)&hash, 0, 0};
    fx_native(H_HELD_WEAPON, a, 5, out);
    return hash;
}

/* FUN_00168501 .text 0x68539..0x6855d, three times over: `(p - 0x800000000000) mod 2^64 >= 0xffff800000010000`
 * and the low three bits clear. That range is a user-space pointer outside the low 64 KiB hole. */
static int pointer_ok(uint64_t p)
{
    return !(p & 7u) && p >= 0x10000u && p < 0x800000000000ull;
}

/* FUN_00168501 (.text 0x68501): the owner of the HUD entry of a weapon, 0 when there is none. */
static uintptr_t hud_owner(uint32_t weapon)
{
    uint32_t key = 0;
    uintptr_t record, owner, entry;
    const uint64_t arg[1] = {weapon};
    for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i) /* .text 0x68509..0x68528: last match wins */
        if (kWeaponList[i].hash == weapon) key = kWeaponList[i].w08;
    if (key == 0) return 0; /* .text 0x6852a */
    record = (uintptr_t)fx_call(A_ASSET_LOOKUP, arg, 1);
    if (!pointer_ok(record)) return 0;
    owner = fx_read64(record + XH_OFF_LINK);
    if (!pointer_ok(owner)) return 0;
    entry = fx_read64(owner + XH_OFF_ENTRY);
    if (!pointer_ok(entry)) return 0;
    return fx_read32(entry + XH_OFF_KEY) == key ? owner : 0; /* .text 0x685a7 */
}

/* FUN_0019f081 (.text 0x9f081) */
uintptr_t xhair_style_widget(uint32_t weapon)
{
    uintptr_t owner;
    if (weapon == 0) return 0; /* .text 0x9f081 */
    owner = hud_owner(weapon);
    return owner ? fx_read64(owner + XH_OFF_ENTRY) : 0; /* .text 0x9f093 */
}

void xhair_style_tick(uint32_t frame)
{
    const int32_t style = g_weapon.crosshairStyle; /* word 0x184a04 */
    const uintptr_t owned = s_state.owned;         /* word 0x184a08 */
    const uint32_t index = (style > 0 && style <= (int32_t)XHAIR_STYLE_COUNT - 1) ? (uint32_t)style : XHAIR_STYLE_GAME;
    const uint32_t value = kXhairStyleHash[index]; /* .text 0x20bfb/0x20c07 */
    uintptr_t entry;
    uint32_t held = 0;
    FxEntity ped = {{0, 0}};

    /* .text 0x20b67..0x20b80: nothing chosen and nothing owned: no crosshair word is touched from here. v0.6 may
     * still run the player lookup of 0x20b94 for the words of the next block (0x20b82) and leaves at 0x20bd5. */
    if (style == 0 && owned == 0) return;
    /* .text 0x20b94: no player -> held stays 0 and the held-weapon native is not called (.text 0x20c27) */
    const int player = fx_player(&ped);
    /* .text 0x20bc0: the same "style or owned" test as 0x20b67, true here by the return above */
    /* .text 0x20c0b: every tenth frame, or as soon as the value is not the owned one */
    if (frame % XH_RECHECK != 0 && value == s_state.value) return;
    if (player && index != XHAIR_STYLE_GAME) held = held_weapon(ped);

    if (owned != 0) {
        if (held == s_state.weapon && value == s_state.value) return; /* .text 0x20c64: nothing changed */
        /* .text 0x20c6a..0x20cac: give the fields back, but only to the entry we overwrote and only while
         * +0x254 still holds our value. Ownership ends either way. */
        if (xhair_style_widget(s_state.weapon) == owned && fx_read32(owned + XH_OFF_A) == s_state.value) {
            fx_write32(owned + XH_OFF_A, s_state.savedA);
            fx_write32(owned + XH_OFF_B, s_state.savedB);
        }
        s_state.owned = 0;
        s_state.value = 0;
    }
    /* .text 0x20cb3: "Game" only restores */
    if (index == XHAIR_STYLE_GAME) return;
    /* .text 0x20cbb */
    entry = xhair_style_widget(held);
    if (entry == 0) return;
    s_state.owned = entry;
    s_state.weapon = held;
    s_state.value = value;
    s_state.savedA = fx_read32(entry + XH_OFF_A);
    s_state.savedB = fx_read32(entry + XH_OFF_B);
    fx_write32(entry + XH_OFF_B, value); /* .text 0x20d01 */
    fx_write32(entry + XH_OFF_A, value); /* .text 0x20d08 */
}

#ifdef XHAIR_STYLE_TEST
void xhair_style_test_reset(void)
{
    s_state.owned = 0;
    s_state.weapon = 0;
    s_state.value = 0;
    s_state.savedA = 0;
    s_state.savedB = 0;
}
#endif
