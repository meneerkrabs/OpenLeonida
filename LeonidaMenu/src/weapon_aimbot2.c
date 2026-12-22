/* Weapon > Aimbot (v0.6 p221), game side. See weapon_aimbot2.h.
 *
 * EVIDENCE. Transcribed line by line from the v0.6 menu-ELF (leonida06-menu.elf). The tick is
 * the block .text 0xae50..0xb804 of the big per-frame function; the helpers are
 * FUN_00167e07 (.text 0x67e07, target search), FUN_00167b97 (.text 0x67b97, knockdown jets),
 * FUN_00168371 (.text 0x68371, aim point), FUN_00168473 (.text 0x68473 — decompiled as
 * functions/0x168473.c; Ghidra rebases the menu image at 0x100000), FUN_001685b5 (.text
 * 0x685b5, named field save/zero/restore map) and FUN_001688d1/FUN_00168501 (.text 0x688d1 /
 * 0x68501, weapon-settings resolvers). The native dispatcher is menu 0x5b9cf and adds 0x400000
 * itself, so every handler below is image offset + 0x400000 (the convention of
 * tools/game/native_handlers.tsv). Raw pointer reads (FUN_0015b09c: movq (%rdi), %rax) and
 * plain game calls carry no bias: those addresses are runtime addresses as-is, the rule
 * weapon_ballistics.c (0x1ed7be0) and fun_storm.c already use.
 *
 * Row map (v0.6 row order of p221 -> storage word -> acting block):
 *   Aimbot (hold L2)          g_weapon.aimbotHold    0x14eaa4  gate 0xaeee; aim write
 *                             0x6f1ec60 {heading, pitch} at 0xb57d; release 0xae50..0xaea3
 *   Silent aim                g_weapon.silentAim     0x14eaa8  gates 0xb07f, 0xb188, 0xb598;
 *                             shot-direction override (projectile on the aim point) 0xb6ed
 *   Silent aim mode           g_weapon.silentAimMode 0x14eb00  branch 0xb695: 0 = projectile,
 *                             other = camera lock with the knockdown jets FUN_00167b97
 *   Aim at                    g_weapon.aimAt         0x14ecb0  fraction table 0xd4af0 =
 *                             {0.2, 0.65} (0x6837e sete), position-query ABI 0x683a2/0x5b296
 *   Target animals            g_weapon.targetAnimals 0x119068  .text 0x6814a
 *   Target police             g_weapon.targetPolice  0x119070  .text 0x68297
 *   Target people in vehicles g_weapon.targetVehicleOccupants 0x11906c  .text 0x68181
 *   No recoil                 g_weapon.noRecoil      0x14eab8  registry/undo map 0x68473/0x685b5
 *   No sway                   g_weapon.noSway        0x14eabc  same, record flag 1 (weapon 11)
 *
 * Blockages (each row that hits one stays inert, nothing is invented):
 *   - Recoil/sway use the separate handling tick. No aim or projectile dispatch there.
 *   - The aim-point skeleton branch (.text 0x683a7..0x68465) needs the bone-name cache
 *     FUN_0015b716, a per-character game-string resolver; it is not transcribed. The port
 *     always returns the direct matrix point, which is exactly the v0.6 fallback at 0x6846a.
 *   - The v0.6 notification prints (0x25d72 at 0xae97, 0xb7ff and inside FUN_00167b97) are left
 *     out, like fun_storm.c; the counters they gate (0x14eafc, 0x14ead4) are kept.
 *   - The menu-spawned exclusion handle list (.bss 0x120d30) starts and stays empty: nothing in
 *     this port writes it. The game-side exclusion list (0xb570508, key 0x6f0783f5) is read.
 *   - The FUN_0015b09c request queue (the ring at 0x920000900) is not ported: an unresolvable
 *     data pointer reads as 0 for the tick, the fun_storm.c convention.
 *
 * The high-fps word 0x14ea28 stays 0 like self_move.c (aim window 4 frames). Nothing here
 * needs console measurement: it is the v0.6 code path one to one.
 */
#include "weapon_aimbot2.h"
#include "fx.h"
#include "weapon_menu.h"
#include "weapon_effects.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_RELEASE_NOTIFY 0x6f07eb0u    /* v0.6 0xae7c: 1 slot (pointer lane); L2 release call */
#define H_VEHICLE_PED_IS_IN 0x6eeeb50u /* tsv: GET_VEHICLE_PED_IS_IN; v0.6 0xb1c7, 3 slots */
#define H_SECOND_PED 0x707c390u        /* hash 0xDA47D31E9BE29968; v0.6 site .text 0x67f09; 0 slots */
#define H_AIMING 0x707db30u            /* v0.6 0xb1f7: 2-slot helper (FUN_0015d01a), bit 0 */
#define H_AIM_WRITE 0x6f1ec60u         /* v0.6 0xb57d: 2 slots {heading|0, pitch|0} */
#define H_KNOCKDOWN 0x70374d0u         /* v0.6 0x67c99 (FUN_001689ee): 2 slots {ped}, bit 0 */
#define H_KNOCK_FORCE 0x6f55d00u       /* v0.6 0x68a68 (FUN_00168a26): 8 slots, the impulse */
#define H_CAMERA_ORIGIN 0x6f1b410u     /* v0.6 0x67dac (FUN_00167d8f): 0 slots, XYZ at out[0] */
#define H_PROJECTILE 0x6fc89d0u        /* v0.6 0xb799: TSV 1468, 12 slots, the shot override */
#define H_RAY_START 0x70d06f0u         /* v0.6 0x5ec4d (wrapper FUN_0015ebd4): 8 slots */
#define H_RAY_GET 0x70cf0a0u           /* v0.6 0x5ecbb (wrapper FUN_0015ebd4): 6 slots */
#define H_HELD_HASH 0x717d7e0u         /* (FUN_0015c18a, menu .text 0x5c18a): 5 slots {ped, &hash} */

/* ---- game data addresses and plain game functions (no bias: pointer reads and naked calls) ---- */
#define A_PED_POOL 0xe0ece80u          /* site .text 0x67f21: pool = FUN_0015b09c(0xe0ece80) */
#define A_LOCAL_PED 0xe0dbcb0u         /* site .text 0x67ef2: local ped object pointer */
#define A_ENTITY_STATES 0xb4f6398u     /* site .text 0x67bae: per-ped state bytes */
#define A_EXCL_TABLE 0xb570508u        /* site .text 0x67f28: exclusion table query hash */
#define A_EXCL_KEY 0x6f0783f5u         /* site .text 0x67f66: exclusion list key in the table */
#define A_EXCL_CAP 0xb570510u          /* site .text 0x67f3d: cap u32, clamped to 300 */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5bae8 (FUN_0015bae8): Entity -> object */
#define A_HANDLE_FROM_ENTITY 0xc962f0u /* site .text 0x5ce1b (FUN_0015ce1b): object -> Entity */
#define A_PED_SETTINGS 0x73a3c0u       /* site .text 0x5bfd6 (FUN_0015bfc3): ped id -> settings */
#define A_PED_CLASS 0x4226d0u          /* site .text 0x5c013 (FUN_0015c049): ped class lookup */
#define A_PED_CLASS2 0x897140u         /* site .text 0x5c030 (FUN_0015c049): second class check */
#define A_WEAPON_LOOKUP 0x1ed7be0u     /* site .text 0x6852e (FUN_00168501): id -> settings object */
#define A_COMPONENT_CLASS 0xac6080u    /* site .text 0xb260: ped id -> class-info object */
#define A_COMPONENT_OCC 0x411560u      /* site .text 0x6815f: ped id -> occupancy object */
#define A_COMPONENT_MODEL 0x82de50u    /* site .text 0x6816c: ped id -> model-info object */
#define A_WEAPON_REGISTRY 0xc986260u   /* site .text 0x688d3 (FUN_001688d1): registry root */
#define A_CAM_FORWARD 0xdc26980u       /* site .text 0x67de5 (FUN_00167d8f): camera forward XYZ */

/* ---- v0.6 constants (menu rodata) ---- */
#define K_RELEASE_FRAMES 30u           /* 0xae64: frames on the same key before the release call */
#define K_LATCH_WINDOW 4u              /* 0xb25a: recent-aim window with the high-fps word at 0 */
#define K_AIM_FLAG_MASK 0x13u          /* 0xb1e2: weapon flags that skip the latch block */
#define K_FLAG_DEFAULT 0x10u           /* 0xaf0c: flags byte when the list has no entry */
#define K_UNHASH_A 0x5595784fu         /* 0xaf76: forced back to K_FLAG_DEFAULT */
#define K_UNHASH_B 0xa2719263u         /* 0xaf8f: forced back to K_FLAG_DEFAULT */
#define K_FIELD_CAP 0x40u              /* 0xb03f/0x68850: saved-field limit (0x14eb10) */
#define K_REGISTRY_CAP 0x14u           /* 0x684b8: recoil/sway registry slots */
#define K_MAP_MAGIC 0xa518270u         /* 0x6861d: field-map node signature */
#define K_STATE_BYTE 5u                /* 0xb329/0x67c35: state >= 5 drops the cached target */
#define K_CLASS3 3u                    /* 0xb305/0x67c05: object type byte of a ped */
#define K_LIST_CAP 0x100u              /* 0x688... FUN_001688d1: registry table scan cap */
#define K_KNOCK_RANGE 4.0f             /* 0xd3824: minimum 2D distance for a jet */
#define K_KNOCK_PULL 0.8f              /* 0xd3708: jet impulse step backwards per hit */
#define K_KNOCK_Z (-1.0f)              /* 0xd36fc: jet target z offset */
#define K_JETS 4                       /* 0xb6d9: knockdown jet count per lock */
#define K_JET_FRAMES 10u               /* 0x67bd5: frames between two jets */
#define K_JET_PRINTS 6                 /* 0x67d12: print cap (prints left out, counter kept) */
#define K_LOCK_DELAY 10u               /* 0xb6bb: re-lock timestamp = frame - 10 */
#define K_SEARCH_RADIUS 150.0f         /* 0xd3684: target search radius */
#define K_MIN_PLAYER_DIST 1.0f         /* 0xd3650: candidate at least this far from the ped */
#define K_DIR_EPS 0.01f                /* 0xd3858: direction normalizer epsilon */
#define K_SCORE_BIAS 2.0f              /* 0xd37bc: dot-product score offset */
#define K_NEAR_SCORE_R 40.0f           /* 0xd3870: near-mode score radius */
#define K_AIM_Z 0.3f                   /* 0xd39bc: candidate query point z lift */
#define K_CAM_Z 0.6f                   /* 0xd36ec: LOS ray start z lift */
#define K_SILENT_MAX 10.0f             /* 0xd3654: flag&4 weapons skip the override inside this */
#define K_SHOT_AIM_BACK 0.75f          /* 0xd39f0: projectile start = aim - this * dir */
#define K_SHOT_AIM_FWD 0.3f            /* 0xd39bc: projectile end = aim + this * dir */
#define K_SHOT_Z_DROP 0.6f             /* 0xd376c: the z delta is lowered by this pre-normal */
#define K_SHOT_DAMAGE 50u              /* 0xb6fb: projectile slot 4 */
#define K_SHOT_ONE 1u                  /* 0xb734: slots 5, 9 and 11 */
#define K_SHOT_MINUS1 0xbf800000u      /* 0xb73c: slot 10 float bits = -1.0f */
#define K_WRAP_PI 3.14159274f          /* 0xd39ec */
#define K_WRAP_2PI 6.28318548f         /* 0xd3604 */
#define K_WRAP_N2PI (-6.28318548f)     /* 0xd3988 */
#define K_HUMAN_MODEL 0xf6a70676u      /* 0x68153: archetype + 0x264 when Target animals is off */
#define K_POLICE_HASH_A 0xa49e591cu    /* 0x682c9: attach + 0x10 hash, skipped without police */
#define K_POLICE_HASH_B 0xad7b8c13u    /* 0x682d5: attach + 0x10 hash, skipped without police */
#define K_TYPE_BITS 0x380000u          /* 0x68212: obj+0xe8 field */
#define K_TYPE_SKIP 0x180000u          /* 0x68219: ... == this skips the candidate */
#define K_SEAT_BIT 0x20u               /* 0x68198: occupancy + 0x10 bit of a seated ped */

/* Row 4: the two aim fractions, .rodata 0xd4af0 = {0.2, 0.65}; index 0x6837e sete. */
static const float kAimFraction[2] = {0.2f, 0.65f};
/* Search score thresholds, .rodata 0xd4730 = {0.77, 0.97}: normal / near mode. */
static const float kAimScore[2] = {0.76999998f, 0.97000003f};
/* Recoil/sway weapon hashes, .rodata 0xfb720; the 11th registers with flag 1 (no sway). */
static const uint32_t kAimWeapons[11] = {
    0x588d49f4u, 0x9b40cfecu, 0xb1466f77u, 0xe9008dddu, 0x25e81695u, 0xd6187df6u,
    0xec4b1c5eu, 0x82065ddfu, 0xe1233cf9u, 0x9c63898au, 0xd4c691cbu};
/* Field-map node names, .rodata 0xfb770 (8 slots), positionally paired with the per-node
 * (offset, count) byte pairs at 0xfb750; the walker compares index-for-index and stops at 3. */
static const uint64_t kFieldNames[8] = {
    0xa78d3b8u, 0xa78d418u, 0xa78d4d8u, 0u,
    0xef98fd0e9323dac4ull, 0x016f18029acf60dcull, 0x8c89f165306775f6ull, 0x590ff68436e74621ull};
static const uint8_t kFieldPairs[8][9] = {
    {0x10, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x08, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x18, 0x01, 0x20, 0x04, 0x48, 0x01, 0x50, 0x04, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
};

/* ---- v0.6 persistent state (.data/.bss words) ---- */
static int32_t s_hold_key;      /* 0x14ea98 */
static uint32_t s_hold_frame;   /* 0x14ea9c */
static uint32_t s_aim_frame;    /* 0x14eacc, frame | 1 */
static uint32_t s_prev_hash;    /* 0x14eaac */
static uint32_t s_field_count;  /* 0x14eab0 */
static int32_t s_registry_n;    /* 0x14eab4 */
static uint32_t s_last_class;   /* 0x14ead0 */
static int32_t s_stage;         /* 0x14ead4 */
static uint32_t s_stage_frame;  /* 0x14ead8 */
static volatile uint32_t s_aim_tick;  /* 0x14eadc, write-only in the block (volatile: kept) */
static uintptr_t s_cache_obj;   /* 0x14eac0 */
static uint32_t s_cache_id;     /* 0x14eac8 */
static uint8_t s_class_latch;   /* 0x14eae0 */
static uintptr_t s_knock_obj;   /* 0x14eae8 */
static uint32_t s_knock_id;     /* 0x14eaf0 */
static uint32_t s_knock_frame;  /* 0x14eaf4 */
static int32_t s_knock_jets;    /* 0x14eaf8 */
static int32_t s_knock_prints;  /* 0x14eafc */
static uintptr_t s_field_owner, s_field_addr[K_FIELD_CAP];
static uint32_t s_fields[K_FIELD_CAP];  /* 0x14eb10 */
static struct { uintptr_t owner; uint32_t hash; uint16_t saved; uint16_t flag; } s_reg[K_REGISTRY_CAP]; /* 0x14ec10 */

static volatile int s_field_writes; /* field/registry stores */

/* FUN_0015b09c's acceptance test for a game pointer (0x5b09f..0x5b0c3). */
static int pointer_ok(uint64_t p)
{
    return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

static float as_float(uint32_t bits)
{
    union { uint32_t u; float f; } v = {.u = bits};
    return v.f;
}

static float rd_f(uintptr_t addr) { return as_float(fx_read32(addr)); }

/* FUN_0015b09c (.text 0x5b09c) as a plain read; its request queue is a documented omission. */
static uintptr_t table_ptr(uintptr_t addr)
{
    uintptr_t p = (uintptr_t)fx_read64(addr);
    return pointer_ok(p) ? p : 0;
}

/* FUN_0015bf8e (.text 0x5bf8e): obj->0x9c id through a plain game lookup, pointer-checked. */
static uintptr_t comp_from_id(uintptr_t fn, uintptr_t obj)
{
    if (!pointer_ok(obj)) return 0;
    const uint64_t key[] = {fx_read32(obj + 0x9c)};
    uintptr_t p = (uintptr_t)fx_call(fn, key, 1);
    return pointer_ok(p) ? p : 0;
}

/* FUN_0015c049 (.text 0x5c049): type byte 3 plus the two class lookups; nonzero = valid. */
static int ped_ok(uintptr_t obj)
{
    if (!pointer_ok(obj) || (fx_read32(obj + 0x30) & 0xffu) != K_CLASS3) return 0;
    const uint64_t id[] = {fx_read32(obj + 0x9c)};
    if (!fx_call(A_PED_CLASS, id, 1)) return 0;
    if (!pointer_ok(fx_read64(obj + 0x38))) return 0;
    return fx_call(A_PED_CLASS2, id, 1) != 0;
}

/* FUN_0015bfc3 (.text 0x5bfc3): nonzero when ALL three config flags of .rodata 0xfce40 are
 * set (the ped is skipped); 0 = plain ped. Null or invalid settings also answer 0
 * (0x5bfe1..0x5c003), so a ped without a settings object stays a candidate. */
static const uint32_t kSkipFlags[3] = {138u, 143u, 154u};
static int plain_ped(uintptr_t obj)
{
    if (!pointer_ok(obj)) return 0;
    const uint64_t id[] = {fx_read32(obj + 0x9c)};
    uintptr_t settings = (uintptr_t)fx_call(A_PED_SETTINGS, id, 1);
    if (!pointer_ok(settings)) return 0; /* 0x5bfe1..0x5c003: no settings object -> 0 */
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t flag = kSkipFlags[i];
        uint32_t word = fx_read32(settings + 0x15c8u + (uintptr_t)(flag >> 5) * 4u);
        if (!(word & (uint32_t)1 << (flag & 31u))) return 0; /* 0x5c02a: a clear bit ends at 0 */
    }
    return 1; /* all three set: FUN_0015bfc3 answers 1 or 2, the search rejects the ped */
}

/* FUN_0015b322 (.text 0x5b322): live ped pool slot, 0 when absent. */
static uintptr_t ped_at(uintptr_t pool, uint32_t index)
{
    uint32_t capacity = fx_read32(pool + 0x0c);
    if (index >= capacity) return 0;
    uintptr_t slots = (uintptr_t)fx_read64(pool + 0x20);
    if (!pointer_ok(slots)) return 0;
    if (~fx_read32(slots + (uintptr_t)index * 4u) & 0x1ffffu) return 0;
    uintptr_t base = (uintptr_t)fx_read64(pool);
    if (!base) return 0;
    return base + (uintptr_t)fx_read32(pool + 8) * index;
}

/* FUN_0015bae8 (.text 0x5bae8): Entity handle -> object, via game 0xaccc70. */
static uintptr_t obj_of(FxEntity e)
{
    if (!fx_valid(e)) return 0;
    const uint64_t arg[] = {(uintptr_t)&e};
    uintptr_t p = (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, arg, 1);
    return pointer_ok(p) ? p : 0;
}

/* FUN_0015ce1b (.text 0x5ce1b): object -> Entity through game 0xc962f0 (flag 2, fun_storm form). */
static FxEntity handle_of(uintptr_t obj)
{
    FxEntity e = {{0, 0}};
    if (!pointer_ok(obj)) return e;
    uint64_t a[3] = {obj, (uintptr_t)&e, 2};
    fx_call(A_HANDLE_FROM_ENTITY, a, 3);
    return e;
}

/* FUN_0015c18a (.text 0x5c18a): the held-weapon hash of the player ped. */
static uint32_t held_hash(FxEntity ped)
{
    uint32_t hash = 0;
    const uint64_t args[5] = {ped.slot[0], ped.slot[1], (uintptr_t)&hash, 0, 0};
    fx_native(H_HELD_HASH, args, 5, 0);
    return hash;
}

/* FUN_00168501 (.text 0x68501): weapon hash -> id (kWeaponList +0x08, table 0xef550) ->
 * game 0x1ed7be0 -> +0x28, with the +0x10 / +8 id re-check. */
static uintptr_t weapon_settings(uint32_t hash)
{
    uint32_t id = 0;
    for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i)
        if (kWeaponList[i].hash == hash) { id = kWeaponList[i].w08; break; }
    if (!id) return 0;
    const uint64_t key[] = {id};
    uintptr_t r = (uintptr_t)fx_call(A_WEAPON_LOOKUP, key, 1);
    if (!pointer_ok(r)) return 0;
    uintptr_t a = (uintptr_t)fx_read64(r + 0x28);
    if (!pointer_ok(a)) return 0;
    uintptr_t b = (uintptr_t)fx_read64(a + 0x10);
    if (!pointer_ok(b) || fx_read32(b + 8) != id) return 0;
    return a;
}

/* FUN_001688d1 (.text 0x688d1): weapon hash -> settings object through the game registry at
 * 0xc986260 (list of hash tables, buckets of {u32 hash, pad, u64 value, u64 next}). */
static uintptr_t weapon_obj(uint32_t hash)
{
    uintptr_t root = (uintptr_t)fx_read64(A_WEAPON_REGISTRY);
    if (!pointer_ok(root)) return 0;
    uintptr_t list = (uintptr_t)fx_read64(root + 8);
    if (!pointer_ok(list)) return 0;
    uint32_t count = fx_read32(root + 4);
    if (count > K_LIST_CAP) count = K_LIST_CAP;
    for (uint32_t i = 0; i < count; ++i) {
        uintptr_t entry = (uintptr_t)fx_read64(list + (uintptr_t)i * 8u);
        if (!pointer_ok(entry)) continue;
        uintptr_t ht = (uintptr_t)fx_read64(entry + 0x18);
        uint32_t buckets = fx_read32(entry + 0x20);
        if (!pointer_ok(ht) || !buckets) continue;
        uintptr_t node = (uintptr_t)fx_read64(ht + (uintptr_t)(hash % buckets) * 8u);
        for (unsigned depth = 0; depth < K_LIST_CAP && pointer_ok(node); ++depth) {
            if (fx_read32(node) == hash) {
                uintptr_t v = (uintptr_t)fx_read64(node + 8);
                if (!pointer_ok(v)) return 0;
                return fx_read32(v + 8) == hash ? v : 0;
            }
            node = (uintptr_t)fx_read64(node + 16);
        }
    }
    return 0;
}

/* FUN_001685b5 (.text 0x685b5): the named field map of a settings object.
 * mode 0 counts, 1 saves into buf, 2 zeroes, 3 restores from buf; returns the slot total.
 * The walk is obj->0x70 -> +0x10 (signature 0xa518270) -> +0x20 list of entries; entry +8
 * holds one inline node and entry +0x30 a list of up to 8 more (u16 counts at +0x10 of each
 * 0x18-stride slot). Node k of a list is positionally bound to kFieldNames[k]/kFieldPairs[k],
 * bounded at 3 (0x687ee cmp $3). Per matched node the 9-byte record walks (offset, count)
 * pairs until an offset of 0. Modes 2/3 (and out-of-range saves) store into game memory:
 * mode 2/3 writes require the saved field address and an unchanged or zero value. */
static int field_map(uintptr_t obj, uint32_t* buf, int mode)
{
    uintptr_t root = (uintptr_t)fx_read64(obj + 0x70);
    if (!pointer_ok(root)) return 0;
    uintptr_t map = (uintptr_t)fx_read64(root + 0x10);
    if (!pointer_ok(map) || fx_read32(map) != K_MAP_MAGIC) return 0;
    uintptr_t arr = (uintptr_t)fx_read64(map + 0x20);
    if (!pointer_ok(arr)) return 0;
    uint32_t count = fx_read32(map + 0x28) & 0xffffu;
    if (count > 8u) count = 8u;
    int total = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uintptr_t elem = (uintptr_t)fx_read64(arr + (uintptr_t)i * 8u);
        if (!pointer_ok(elem)) continue;
        for (int j = -1; j < 8; ++j) {
            uintptr_t base = 0;
            uint32_t nodes;
            if (j == -1) {
                base = elem + 8;                                   /* 0x686c3: the inline slot */
                nodes = 1;
            } else {
                uintptr_t subs = (uintptr_t)fx_read64(elem + 0x30); /* 0x686c3 */
                if (!pointer_ok(subs)) break;
                base = (uintptr_t)fx_read64(subs + 8u + (uintptr_t)j * 0x18u);
                if (!pointer_ok(base)) continue;
                nodes = fx_read32(subs + 0x10u + (uintptr_t)j * 0x18u) & 0xffffu;
                if (nodes > 8u) nodes = 8u;                        /* 0x68701: the u16 caps at 8 */
            }
            for (uint32_t k = 0; k < nodes && k < 3u; ++k) {       /* 0x687ee: bounded at 3 */
                uintptr_t node = (uintptr_t)fx_read64(base + (uintptr_t)k * 8u);
                if (!pointer_ok(node)) continue;
                if (fx_read64(node) != kFieldNames[k]) continue;   /* 0x68823, index-for-index */
                const uint8_t* rec = kFieldPairs[k];
                for (int p = 0; p < 4 && rec[0] != 0; ++p, rec += 2) {
                    uint32_t off = rec[0], slots = rec[1];         /* 0x68828/0x68831 */
                    for (uint32_t q = 0; q < slots; ++q) {
                        int idx = total + (int)q;
                        uintptr_t at = node + off + (uintptr_t)q * 4u;
                        if (mode == 1) {
                            if ((uint32_t)idx >= K_FIELD_CAP) continue;
                            s_field_addr[idx] = at;
                            buf[idx] = fx_read32(at); /* 0x68850 */
                        } else if (mode >= 2) {
                            /* Same-sized replacement maps and foreign edits are not ours. */
                            if ((uint32_t)idx >= K_FIELD_CAP || s_field_addr[idx] != at) continue;
                            uint32_t now = fx_read32(at);
                            if (now && now != buf[idx]) continue;
                            fx_write32(at, mode == 3 ? buf[idx] : 0u);
                            ++s_field_writes;
                        }
                    }
                    total += (int)slots;                           /* 0x6887c, written or not */
                }
            }
        }
    }
    return total;
}

/* FUN_00168473 (.text 0x68473, decompiled functions/0x168473.c): register a weapon hash with
 * the u16 saved from settings+0x30 and the row flag; skip when present or the map is full. */
static void reg_add(uint32_t hash, uint16_t flag)
{
    for (int32_t i = 0; i < s_registry_n; ++i)
        if (s_reg[i].hash == hash) return;
    if (s_registry_n >= (int32_t)K_REGISTRY_CAP) return;
    uintptr_t obj = weapon_obj(hash);
    if (!pointer_ok(obj)) return;
    s_reg[s_registry_n].owner = obj;
    s_reg[s_registry_n].hash = hash;
    s_reg[s_registry_n].saved = (uint16_t)(fx_read32(obj + 0x30) & 0xffffu); /* 0x684dc */
    s_reg[s_registry_n].flag = flag;
    ++s_registry_n;
}

/* FUN_0015b296 (.text 0x5b296): local (dx, dy, dz) through the entity matrix. Sector cells
 * +0x7c/+0x7e count 32 world units each (0xd3a74); scales at +0x5c/+0x6c (1.0 + scale). */
static void mat_point(uintptr_t obj, float dx, float dy, float dz, float out[3])
{
    float sx = 1.0f + rd_f(obj + 0x5c);
    float sz = 1.0f + rd_f(obj + 0x6c);
    float lx = dx * sx, ly = dy * sx, lz = dz * sz;
    uint32_t cells = fx_read32(obj + 0x7c);
    float cx = 32.0f * (float)(int16_t)(cells & 0xffffu);
    float cy = 32.0f * (float)(int16_t)((uint32_t)cells >> 16);
    out[0] = lz * rd_f(obj + 0x60) + ly * rd_f(obj + 0x50) + lx * rd_f(obj + 0x40) +
             cx + rd_f(obj + 0x70);
    out[1] = lz * rd_f(obj + 0x64) + ly * rd_f(obj + 0x54) + lx * rd_f(obj + 0x44) +
             cy + rd_f(obj + 0x74);
    out[2] = lz * rd_f(obj + 0x68) + ly * rd_f(obj + 0x58) + lx * rd_f(obj + 0x48) +
             rd_f(obj + 0x78);
}

/* FUN_0015b90e (.text 0x5b90e): heading of (-a, b) in radians (the polynomial of
 * .rodata 0xd3620..0xd3938; same form as shot_heading in weapon_gameplay.c). */
static float heading_of(float a, float b)
{
    const float y = -a, x = b;
    const float ay = y < 0 ? -y : y, ax = x < 0 ? -x : x;
    const int steep = ay > ax;
    const float hi = steep ? ay : ax;
    if (!(hi > 0.0f)) return 0.0f;
    const float t = (steep ? ax : ay) / hi, s = t * t;
    float r = t * (((((-0.0117212003f * s + 0.0526533201f) * s - 0.116432868f) * s
                   + 0.193543464f) * s - 0.332623482f) * s + 0.999977231f);
    if (steep) r = 1.57079637f - r;
    if (x < 0.0f) r = 3.14159274f - r;
    return r == 0.0f ? 0.0f : (y < 0.0f ? -r : r);
}

/* FUN_00168371 (.text 0x68371), row 4: the aim point of an entity object. Fraction from
 * 0xd4af0[(aimAt != 0)] at 0x6837e; the skeleton branch (.text 0x683a7..0x68465) needs the
 * FUN_0015b716 bone-name cache and is blocked, so this always returns the direct matrix
 * point — the v0.6 fallback at 0x6846a. */
static void aim_point(uintptr_t obj, float out[3])
{
    mat_point(obj, 0.0f, 0.0f, kAimFraction[g_weapon.aimAt != 0], out); /* 0x683a2 */
}

/* FUN_00167b97 (.text 0x67b97), row 3: the knockdown jets. Decrements the jet counter once
 * per 10 frames; the knock native is 0x70374d0 {ped}, the follow-up impulse 0x6f55d00 with
 * 8 slots {pos - 0.8*dir, z - 1.0, type (0xd39d4 bits = 2), 0, 0, 0, 1, 0}. Prints left out. */
static void knockdown_tick(uint32_t frame, const float player_pos[3])
{
    if (!pointer_ok(s_knock_obj) || s_knock_jets <= 0) return;                  /* 0x67bc1 */
    if (frame - s_knock_frame < K_JET_FRAMES) return;                          /* 0x67bd5 */
    --s_knock_jets;                                                            /* 0x67bde */
    s_knock_frame = frame;                                                     /* 0x67bec */
    if (fx_read32(s_knock_obj + 0x9c) != s_knock_id) { s_knock_jets = 0; return; } /* 0x67bf9 */
    if ((fx_read32(s_knock_obj + 0x30) & 0xffu) != K_CLASS3) { s_knock_jets = 0; return; }
    if (!ped_ok(s_knock_obj)) { s_knock_jets = 0; return; }                    /* 0x67c13 */
    uintptr_t states = table_ptr(A_ENTITY_STATES);
    if (pointer_ok(states)) {
        uint8_t b = (uint8_t)(fx_read32(states + ((uintptr_t)s_knock_id & 0x1ffffu)) & 0xffu);
        if (b >= K_STATE_BYTE) { s_knock_jets = 0; return; }                   /* 0x67c35 */
    }
    FxEntity handle = handle_of(s_knock_obj);                                  /* 0x67c42 */
    float pos[3];
    mat_point(s_knock_obj, 0.0f, 0.0f, 0.0f, pos);                             /* 0x67c5d */
    float dx = pos[0] - player_pos[0], dy = pos[1] - player_pos[1];
    float d2d = __builtin_sqrtf(dx * dx + dy * dy);
    if (d2d < K_KNOCK_RANGE) { s_knock_jets = 0; return; }                     /* 0x67c8f -> 0x67d7d */
    const uint64_t knock[2] = {handle.slot[0], handle.slot[1]};
    uint64_t out[4] = {0, 0, 0, 0};
    fx_native(H_KNOCKDOWN, knock, 2, out);                                     /* 0x67cb7 */
    if (out[0] & 1u) { s_knock_jets = 0; return; }                             /* 0x67cd5 */
    float ix = pos[0] - K_KNOCK_PULL * (dx / d2d);                             /* 0x67cee */
    float iy = pos[1] - K_KNOCK_PULL * (dy / d2d);                             /* 0x67ce9 */
    float iz = pos[2] + K_KNOCK_Z;                                             /* 0x67cfc */
    const uint64_t force[8] = {fx_xy(ix, iy), fx_float(iz), 2u, 0, 0, 0, 1, 0}; /* 0xd39d4 bits */
    fx_native(H_KNOCK_FORCE, force, 8, 0);                                     /* 0x67d04 */
    if (s_knock_prints <= K_JET_PRINTS) ++s_knock_prints;                      /* 0x67d0f */
}

/* FUN_00167e07 (.text 0x67e07): the target search. cam/fwd = the camera trace, ppos = the
 * player coords, player = the player ped, near_mode = the silent-aim re-search. Returns a ped
 * object with a clear line of sight, or 0. */
static uintptr_t target_search(const float cam[3], const float fwd[3], const float ppos[3],
                               FxEntity player, int near_mode)
{
    uintptr_t excl[34]; /* local_218: local ped, second ped, the menu handle slots */
    int nexcl = 0;
    uintptr_t local = table_ptr(A_LOCAL_PED);                                  /* 0x67ef2 */
    if (local) excl[nexcl++] = local;
    uint64_t out[4] = {0, 0, 0, 0};
    fx_native(H_SECOND_PED, 0, 0, out);                                        /* 0x67f09 */
    uintptr_t second = obj_of((FxEntity){{out[0], out[1]}});
    if (second) excl[nexcl++] = second;
    /* Menu .bss 0x120d30: nothing writes it in this port, so it contributes no entries. */
    uintptr_t t = table_ptr(A_EXCL_TABLE);                                     /* 0x67f28 */
    uint32_t cap = fx_read32(A_EXCL_CAP);                                      /* 0x67f3d */
    if (cap > 300u) cap = 300u;
    uintptr_t list_obj = 0;
    if (pointer_ok(t)) {
        for (uint32_t i = 0; i < cap; ++i) {
            if (fx_read64(t + (uintptr_t)i * 16u) == A_EXCL_KEY) {
                list_obj = (uintptr_t)fx_read64(t + (uintptr_t)i * 16u + 8u);
                break;
            }
        }
    }
    if (!pointer_ok(list_obj)) list_obj = 0;                                   /* 0x67f1c */
    uintptr_t pool = table_ptr(A_PED_POOL);                                    /* 0x67f21 */
    uint32_t count = 0;
    if (pointer_ok(pool)) {
        count = fx_read32(pool + 0xc);
        if (count > 0x1000u) count = 0x1000u;                                  /* 0x67f39 */
    }
    float thresh = kAimScore[near_mode != 0];                                  /* 0x67f5e */
    uintptr_t best[4] = {0, 0, 0, 0};
    float score[4] = {0, 0, 0, 0};
    uintptr_t states = table_ptr(A_ENTITY_STATES);                             /* 0x680bc */
    for (uint32_t i = 0; i < count; ++i) {
        uintptr_t ped = ped_at(pool, i);                                       /* 0x67f75 */
        if (!ped || (fx_read32(ped + 0x30) & 0xffu) != K_CLASS3) continue;
        float pos[3];
        mat_point(ped, 0.0f, 0.0f, K_AIM_Z, pos);                              /* 0x67f9b */
        float dx = pos[0] - cam[0], dy = pos[1] - cam[1], dz = pos[2] - cam[2];
        float dist3 = __builtin_sqrtf(dx * dx + dy * dy + dz * dz);
        float sc = 0;
        if (dist3 <= K_SEARCH_RADIUS) {                                        /* 0x67fc4 */
            float px = pos[0] - ppos[0], py = pos[1] - ppos[1], pz = pos[2] - ppos[2];
            float dp = __builtin_sqrtf(px * px + py * py + pz * pz);
            if (dp >= K_MIN_PLAYER_DIST) {                                     /* 0x67ff2 */
                float dot = (dz * fwd[2] + dy * fwd[1] + dx * fwd[0]) / (dist3 + K_DIR_EPS);
                if (dot <= thresh) {                                           /* 0x6803b */
                    if (near_mode) sc = (dp < K_NEAR_SCORE_R) ? 1.0f - dp / K_NEAR_SCORE_R : 0.0f;
                } else {
                    sc = dot + K_SCORE_BIAS;                                   /* 0x680a2 */
                }
            }
        }
        if (!(sc > score[0])) continue;                                        /* 0x680a9 */
        int skip = 0;
        for (int e = 0; e < nexcl && !skip; ++e) skip = excl[e] == ped;        /* 0x680d2 */
        if (skip) continue;
        uintptr_t archetype = (uintptr_t)fx_read64(ped + 0x20);
        if (!pointer_ok(archetype)) continue;                                  /* 0x680e2 */
        uint64_t tag = fx_read64(archetype + 0x60);                            /* 0x680e7 */
        if (tag == 0xfbf1dae41545b75dull || tag == 0x6b13b6b43f959856ull) continue;
        if (pointer_ok(states) &&
            (uint8_t)(fx_read32(states + ((uintptr_t)fx_read32(ped + 0x9c) & 0x1ffffu)) & 0xffu) > 4u)
            continue;                                                          /* 0x6810e */
        if (!ped_ok(ped) || plain_ped(ped)) continue;                          /* 0x68129 */
        /* .text 0x6814a, row 5: without "Target animals" only the human archetype passes. */
        if (!g_weapon.targetAnimals && fx_read32(archetype + 0x264) != K_HUMAN_MODEL) continue;
        uintptr_t occ = comp_from_id(A_COMPONENT_OCC, ped);                    /* 0x6815f */
        uintptr_t model = comp_from_id(A_COMPONENT_MODEL, ped);                /* 0x6816c */
        /* .text 0x68181, row 7: seat bit 0x20 needs "Target people in vehicles". */
        if (pointer_ok(occ) && !g_weapon.targetVehicleOccupants &&
            (fx_read32(occ + 0x10) & K_SEAT_BIT)) continue;
        uintptr_t attach = 0;
        if (pointer_ok(model)) {
            attach = (uintptr_t)fx_read64(model + 0x50);                       /* 0x681a3 */
            if (!attach) attach = (uintptr_t)fx_read64(model + 0x40);
        }
        if (!pointer_ok(list_obj) || !pointer_ok(attach) ||
            (attach - 0x10000u) >> 16 > 0x7ffffffeu) {
            if ((fx_read32(ped + 0xe8) & K_TYPE_BITS) == K_TYPE_SKIP) continue; /* 0x68219 */
        } else {
            uint32_t cidx = fx_read32(list_obj + 0x146) & 0xffffu;
            uint32_t cls = 0;
            if (cidx < 300u) cls = fx_read32(attach + 0x14u + cidx) & 0xffu;   /* 0x681e8 */
            uint32_t ridx = fx_read32(attach + 0x146) & 0xffffu;
            int rel = 0;
            if (ridx < 300u) {
                uint8_t r = (uint8_t)(fx_read32(list_obj + 0x14u + ridx) & 0xffu);
                rel = (uint8_t)(r - 1u) < 2u;                                  /* 0x681fb */
            }
            if (attach == list_obj || (uint8_t)(cls - 1u) < 2u || rel) continue; /* 0x6827a */
            /* .text 0x68297, row 6: without "Target police" these two attach hashes go. */
            if (!g_weapon.targetPolice) {
                uint32_t ph = fx_read32(attach + 0x10);                        /* 0x68294 */
                if (ph == K_POLICE_HASH_A || ph == K_POLICE_HASH_B) continue;
            }
            if ((fx_read32(ped + 0xe8) & K_TYPE_BITS) == K_TYPE_SKIP && cls < 4u)
                continue;                                                      /* 0x682bb */
        }
        int slot = 3;                                                          /* 0x68224 */
        while (slot > 0 && sc > score[slot - 1]) {
            best[slot] = best[slot - 1];
            score[slot] = score[slot - 1];
            slot = slot - 1;
        }
        best[slot] = ped;
        score[slot] = sc;
    }
    /* 0x682e3..0x6835c: the first candidate with a clear LOS ray (flags slot 1) wins. */
    float start[3] = {ppos[0], ppos[1], ppos[2] + K_CAM_Z};
    for (int i = 0; i < 4; ++i) {
        if (!best[i]) return 0;
        float aim[3], hit[3] = {0, 0, 0};
        int32_t flag = 0;
        aim_point(best[i], aim);                                               /* 0x68331 */
        uint64_t ray[8] = {fx_xy(start[0], start[1]), fx_float(start[2]),
                           fx_xy(aim[0], aim[1]), fx_float(aim[2]), 1u,
                           player.slot[0], player.slot[1], 0};
        uint64_t rid[4] = {0, 0, 0, 0};
        fx_native(H_RAY_START, ray, 8, rid);
        float material[4] = {0, 0, 0, 0}, normal[4] = {0, 0, 0, 0};
        uint64_t res[6] = {rid[0], (uintptr_t)&flag, (uintptr_t)hit,
                           (uintptr_t)material, (uintptr_t)normal, 0};
        fx_native(H_RAY_GET, res, 6, out);
        int blocked = (int32_t)out[0] == 2 && flag != 0; /* FUN_0015ebd4 return, 0x5ecf1 */
        if (!blocked) return best[i];
        (void)hit; (void)material; (void)normal;
    }
    return 0;
}

static void handling(uint32_t hash)
{
    /* 0xaf3a, rows 8/9: register the 10 recoil hashes and (flag 1) the sway hash. */
    if (g_weapon.noRecoil)
        for (unsigned i = 0; i < 10; ++i) reg_add(kAimWeapons[i], 0);
    if (g_weapon.noSway) reg_add(kAimWeapons[10], 1);
    /* 0xaf9e..0xb0ba: the field-map decision matrix of the previous weapon. */
    uintptr_t prev_obj = 0;
    int restored = 0;
    if (s_prev_hash) {
        prev_obj = weapon_settings(s_prev_hash);                               /* 0xafa2 */
        if (pointer_ok(prev_obj) && prev_obj == s_field_owner) {
            if (field_map(prev_obj, s_fields, 0) == (int)s_field_count) {      /* 0xafb9 */
                if (!g_weapon.noRecoil) {
                    field_map(prev_obj, s_fields, 3);                          /* 0xb4e4 restore */
                    restored = 1;
                } else {
                    restored = 1;
                    if (s_prev_hash == hash) field_map(prev_obj, s_fields, 2); /* 0xb4d9 zero */
                }
            }
        }
    }
    /* 0xafe7..0xb07d: on a weapon change with no-recoil active, save the new field map. */
    uint32_t next_hash = s_prev_hash;
    if (g_weapon.noRecoil && s_prev_hash != hash) {
        if (restored && pointer_ok(prev_obj)) field_map(prev_obj, s_fields, 3); /* 0xb012 */
        uintptr_t obj = weapon_settings(hash);                                 /* 0xb019 */
        if (!pointer_ok(obj)) {
            next_hash = 0;                                                     /* 0xb0e9 */
        } else {
            int n = field_map(obj, s_fields, 0);                               /* 0xb034 */
            s_field_count = (uint32_t)n;                                       /* 0xb039 */
            next_hash = 0;
            if (n > 0 && n <= (int)K_FIELD_CAP) {
                s_field_owner = obj;                                       /* 0xb03f */
                field_map(obj, s_fields, 1);                                   /* 0xb055 save */
                uintptr_t sub = (uintptr_t)fx_read64(obj + 0x10);              /* 0xb05a */
                if (pointer_ok(sub)) {
                    reg_add(fx_read32(sub + 0x22c), 0);                        /* 0xb067 */
                    reg_add(fx_read32(sub + 0x230), 0);                        /* 0xb075 */
                }
                next_hash = hash;                                              /* 0xb07a */
            }
        }
    }
    s_prev_hash = g_weapon.noRecoil ? next_hash : 0u;                          /* 0xb0ec..0xb0fa */
    /* 0xb110..0xb147: restore only an owned halfword, then retire it even
     * if the other toggle stays active. Never follow a hash to a new owner. */
    for (int32_t i = s_registry_n - 1; i >= 0; --i) {
        uintptr_t obj = weapon_obj(s_reg[i].hash);
        int on = s_reg[i].flag ? g_weapon.noSway : g_weapon.noRecoil;
        if (obj == s_reg[i].owner && pointer_ok(obj)) {
            uint16_t now = (uint16_t)fx_read32(obj + 0x30);
            if (!now || (on && now == s_reg[i].saved)) {
                fx_write16(obj + 0x30, on ? 0 : s_reg[i].saved);
                ++s_field_writes;
            }
        }
        if (!on) s_reg[i] = s_reg[--s_registry_n];
    }
}

void weapon_handling_tick(void)
{
    if (!g_weapon.noRecoil && !g_weapon.noSway && !s_prev_hash && !s_registry_n) return;
    FxEntity ped;
    if (!fx_player(&ped)) return;
    handling(g_weapon.noRecoil ? held_hash(ped) : 0);
}

void weapon_aimbot2_tick(uint32_t frame, int32_t held_key, int ui_flags, int ui_bits)
{
    uint64_t out[4] = {0, 0, 0, 0};
    /* 0xae50..0xaea3, row 1: the L2 release. The key is whatever the shared pad scan holds;
     * after 30 frames on the same key the release call fires (one pointer slot) and clears. */
    if (held_key != 0) {
        if (held_key == s_hold_key) {
            if (frame - s_hold_frame >= K_RELEASE_FRAMES) {
                uint32_t probe[2] = {0u, (uint32_t)held_key}; /* the 0x4a0 probe buffer */
                const uint64_t args[1] = {(uintptr_t)probe};
                fx_native(H_RELEASE_NOTIFY, args, 1, out);                     /* 0xae81 */
                s_hold_key = 0;                                                /* 0xae9c */
            }
        } else {
            s_hold_key = held_key;                                             /* 0xaea5 */
            s_hold_frame = frame;                                              /* 0xaeab */
        }
    }
    /* 0xaee1: FUN_0015c598 = player entity + coords; failing clears the caches (0xb0c0). */
    FxEntity ped;
    FxVec3 pc;
    if (!fx_player(&ped) || !fx_coords(ped, &pc)) {
        s_cache_obj = 0;                                                       /* 0xb0c0 */
        s_stage = 0;
        s_last_class = 0;
        s_class_latch = 0;
        return;
    }
    const float ppos[3] = {pc.x, pc.y, pc.z};
    int aimbot = g_weapon.aimbotHold != 0;                                     /* 0xaeee, row 1 */
    int silent = g_weapon.silentAim != 0;                                      /* 0xb07f */
    if (!aimbot && !silent && !s_prev_hash && s_registry_n <= 0 &&
        !g_weapon.noRecoil && !g_weapon.noSway) {
        s_cache_obj = 0;
        s_stage = 0;
        s_last_class = 0;
        s_class_latch = 0;
        return;
    }
    /* 0xaefb..0xb107: weapon switch bookkeeping. */
    uint32_t hash = held_hash(ped);                                            /* 0xaf03 */
    uint32_t flags = K_FLAG_DEFAULT;                                           /* 0xaf0a */
    for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i)
        if (kWeaponList[i].hash == hash) { flags = kWeaponList[i].flags; break; } /* 0xaf17 */
    if (hash == K_UNHASH_A || hash == K_UNHASH_B || hash == 0) flags = K_FLAG_DEFAULT; /* 0xaf76 */
    handling(hash);
    /* 0xb16e: the player object; 0 -> end. */
    uintptr_t player_obj = obj_of(ped);
    if (!pointer_ok(player_obj)) return;
    /* 0xb17c/0xb188, rows 1/2: neither row on -> end. */
    if (!aimbot && !silent) return;
    knockdown_tick(frame, ppos);                                               /* 0xb195 */
    /* 0xb1b7..0xb214: the vehicle of the player and the aim latch. */
    const uint64_t veh[3] = {ped.slot[0], ped.slot[1], 0};
    fx_native(H_VEHICLE_PED_IS_IN, veh, 3, out);                               /* 0xb1cf */
    uintptr_t vehicle = obj_of((FxEntity){{out[0], out[1]}});                  /* 0xb1d7 */
    if ((ui_flags | (flags & K_AIM_FLAG_MASK)) == 0) {                         /* 0xb1dc */
        if (pointer_ok(vehicle)) {
            const uint64_t aim[2] = {0, 0};
            fx_native(H_AIMING, aim, 2, out);                                  /* 0xb1fe */
            if (out[0] & 1u) s_aim_frame = frame | 1u;                         /* 0xb20d */
        } else if (ui_bits & 0x100u) {
            s_aim_frame = frame | 1u;                                          /* 0xb207/0xb4c4 */
        }
    }
    /* 0xb221..0xb25c: the recent-aim window (4 frames, the high-fps word stays 0). */
    int recent = 0;
    if (ui_flags == 0 && s_aim_frame != 0)
        recent = (int32_t)(frame - s_aim_frame + 1u) <= (int32_t)K_LATCH_WINDOW;
    /* 0xb260..0xb2d5: the player class word and the re-aim slot. */
    uintptr_t pcomp = comp_from_id(A_COMPONENT_CLASS, player_obj);
    uint32_t pclass = pointer_ok(pcomp) ? fx_read32(pcomp + 0xc4) : 0;
    int slot50 = 0;
    if (s_class_latch == 1) {
        if (pclass != s_last_class && flags == 0)
            slot50 = (int32_t)(frame - s_stage_frame) >= 2;                    /* 0xb2b2 */
    }
    s_last_class = pclass;                                                     /* 0xb2cf */
    s_class_latch = 1;                                                         /* 0xb2d5 */
    /* 0xb2e1..0xb33c: validate the cached target against the state bytes. */
    uintptr_t states = table_ptr(A_ENTITY_STATES);
    if (pointer_ok(s_cache_obj)) {
        int keep = recent;                                                     /* 0xb2ed */
        if (keep && fx_read32(s_cache_obj + 0x9c) == s_cache_id &&
            (fx_read32(s_cache_obj + 0x30) & 0xffu) == K_CLASS3 && ped_ok(s_cache_obj)) {
            if (pointer_ok(states)) {
                uint8_t b = (uint8_t)(fx_read32(states +
                    ((uintptr_t)s_cache_id & 0x1ffffu)) & 0xffu);
                keep = b < K_STATE_BYTE;                                       /* 0xb329 */
            }
        } else {
            keep = 0;
        }
        if (!keep) s_cache_obj = 0;                                            /* 0xb331 */
    }
    uintptr_t target = s_cache_obj;
    /* 0xb33c..0xb34f: the gate. Without aimbot+recent or the class-change slot the tick ends. */
    if (!((aimbot && recent) || slot50)) return;
    /* 0xb355: FUN_00167d8f, the camera position and forward vector. */
    float cam[3], fwd[3];
    fx_native(H_CAMERA_ORIGIN, 0, 0, out);
    cam[0] = as_float((uint32_t)out[0]);
    cam[1] = as_float((uint32_t)(out[0] >> 32));
    cam[2] = as_float((uint32_t)out[1]);
    fwd[0] = rd_f(A_CAM_FORWARD);
    fwd[1] = rd_f(A_CAM_FORWARD + 4);
    fwd[2] = rd_f(A_CAM_FORWARD + 8);
    /* 0xb36a..0xb4f1: cached target or a fresh search (even frames only), then the aim write. */
    int re_aim = 0; /* r13b */
    int do_write = 0;
    if (aimbot) {
        if (!target) {
            if (aimbot && recent) {
                re_aim = 1;                                                    /* 0xb387 */
                if (!(frame & 1u)) {                                           /* 0xb38a */
                    target = target_search(cam, fwd, ppos, ped, 0);            /* 0xb3b5 */
                    if (pointer_ok(target)) {
                        s_cache_obj = target;                                  /* 0xb3c3 */
                        s_cache_id = fx_read32(target + 0x9c);                 /* 0xb3ca */
                        do_write = 1;                                          /* 0xb3d6 -> 0xb3f7 */
                    }
                }
            } else {
                target = 0;                                                    /* 0xb501 */
                re_aim = 1;                                                    /* 0xb4fe */
            }
        } else {
            do_write = (aimbot && recent);                                     /* 0xb3e1 */
        }
    }
    if (do_write && pointer_ok(target)) {
        float aim[3];
        aim_point(target, aim);                                                /* 0xb414, row 4 */
        s_aim_tick = frame;                                                    /* 0xb44c (0x14eadc) */
        float dx = aim[0] - cam[0], dy = aim[1] - cam[1], dz = aim[2] - cam[2];
        uintptr_t self = pointer_ok(vehicle) ? vehicle : player_obj;           /* 0xb410 cmovne */
        float d2d = __builtin_sqrtf(dx * dx + dy * dy);
        float hdg = heading_of(dx, dy);                                        /* 0xb477 */
        hdg -= heading_of(rd_f(self + 0x50), rd_f(self + 0x54));               /* 0xb494/0xb4a3 */
        if (hdg > K_WRAP_PI) hdg += K_WRAP_N2PI;                               /* 0xb4ba */
        else if (hdg < -K_WRAP_PI) hdg += K_WRAP_2PI;                          /* 0xb50d */
        float pitch = heading_of(dz, d2d);                                     /* 0xb552 */
        const uint64_t write[2] = {fx_xy(hdg, 0.0f), fx_xy(pitch, 0.0f)};
        fx_native(H_AIM_WRITE, write, 2, 0);                                   /* 0xb57d, row 1 */
        re_aim = 0;                                                            /* 0xb587 */
    }
    /* 0xb58d: only the class-change re-aim slot carries on into the silent-aim override. */
    if (!slot50) return;
    /* 0xb598, row 2 gate: silent aim. */
    if (!silent) return;
    if (re_aim) target = target_search(cam, fwd, ppos, ped, 1);                /* 0xb5ce, near */
    if (!pointer_ok(target)) return;                                           /* 0xb5d3 */
    float aim2[3];
    aim_point(target, aim2);                                                   /* 0xb5ed */
    float dx = aim2[0] - ppos[0], dy = aim2[1] - ppos[1];
    float dz = aim2[2] - ppos[2] - K_SHOT_Z_DROP;                              /* 0xb625 */
    float dist = __builtin_sqrtf(dx * dx + dy * dy + dz * dz);                 /* 0xb644 */
    if (flags & 4u && (dist < K_SILENT_MAX || pointer_ok(vehicle))) return;    /* 0xb64a..0xb661 */
    float scale = dist + K_DIR_EPS;                                            /* 0xb667 */
    float dir[3] = {dx / scale, dy / scale, dz / scale};                       /* 0xb67a..0xb693 */
    /* 0xb695, row 3 branch: mode 0 fires the projectile on the aim point; any other mode
     * locks the camera on the target and drives the knockdown jets. */
    if (g_weapon.silentAimMode == 0) {
        float sx = aim2[0] - K_SHOT_AIM_BACK * dir[0];                         /* 0xb746 */
        float sy = aim2[1] - K_SHOT_AIM_BACK * dir[1];
        float sz = aim2[2] - K_SHOT_AIM_BACK * dir[2];                         /* 0xb741 */
        float ex = aim2[0] + K_SHOT_AIM_FWD * dir[0];                          /* 0xb77b */
        float ey = aim2[1] + K_SHOT_AIM_FWD * dir[1];
        float ez = aim2[2] + K_SHOT_AIM_FWD * dir[2];                          /* 0xb75c */
        const uint64_t shot[12] = {
            fx_xy(sx, sy), fx_float(sz),                    /* start = aim - 0.75*dir */
            fx_xy(ex, ey), fx_float(ez),                    /* end = aim + 0.3*dir */
            K_SHOT_DAMAGE, K_SHOT_ONE, hash,                /* 50, 1, the held weapon hash */
            ped.slot[0], ped.slot[1], K_SHOT_ONE,           /* owner ped, 1 */
            K_SHOT_MINUS1, K_SHOT_ONE};                     /* -1.0f, 1 */
        fx_native(H_PROJECTILE, shot, 12, 0);                                  /* 0xb79e */
        s_last_class = pointer_ok(pcomp) ? fx_read32(pcomp + 0xc4) : s_last_class; /* 0xb7bd */
        s_stage_frame = frame;                                                 /* 0xb7c9 */
        if (s_stage <= 2) s_stage = s_stage + 1;                               /* 0xb7f0 */
        return;
    }
    /* 0xb69e..0xb6e3: the camera lock (the knockdown path). */
    uint32_t tid = fx_read32(target + 0x9c);
    if (s_knock_jets == 0 || s_knock_id != tid) s_knock_frame = frame - K_LOCK_DELAY; /* 0xb6b5 */
    s_knock_obj = target;                                                      /* 0xb6cc */
    s_knock_id = tid;                                                          /* 0xb6d3 */
    s_knock_jets = K_JETS;                                                     /* 0xb6d9 */
    knockdown_tick(frame, ppos);                                               /* 0xb6e3 */
}

#ifdef WEAPON_AIMBOT2_TEST
void weapon_aimbot2_reset(void)
{
    s_hold_key = 0; s_hold_frame = 0; s_aim_frame = 0; s_prev_hash = 0; s_field_count = 0;
    s_registry_n = 0; s_last_class = 0; s_stage = 0; s_stage_frame = 0; s_aim_tick = 0;
    s_cache_obj = 0; s_cache_id = 0; s_class_latch = 0; s_knock_obj = 0; s_knock_id = 0;
    s_knock_frame = 0; s_knock_jets = 0; s_knock_prints = 0; s_field_writes = 0;
    for (int i = 0; i < (int)K_REGISTRY_CAP; ++i) {
        s_reg[i].hash = 0; s_reg[i].saved = 0; s_reg[i].flag = 0;
    }
    for (int i = 0; i < (int)K_FIELD_CAP; ++i) s_fields[i] = 0;
}

int weapon_aimbot2_registry_count(void) { return s_registry_n; }

int weapon_aimbot2_registry_entry(int i, uint32_t* hash, uint16_t* saved, uint16_t* flag)
{
    if (i < 0 || i >= s_registry_n) return 0;
    *hash = s_reg[i].hash;
    *saved = s_reg[i].saved;
    *flag = s_reg[i].flag;
    return 1;
}

int weapon_aimbot2_field_count(void) { return (int)s_field_count; }
int weapon_aimbot2_field_writes(void) { return s_field_writes; }
#endif
