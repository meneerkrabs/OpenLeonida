#include "self_powers.h"
#include "self_menu.h"
#include "particles_menu.h"
#include "weapon_menu.h"

/* ---- Hulk: god, jump, punch (v0.6 p80 row 11, toggle word 0x182c40) ----
 * The row has one consumer in the whole v0.6 image: the loop at .text 0x99702..0x9979c. It walks the five
 * pointers of the table at vaddr 0xbe3b0, the toggles of five other rows:
 *   0x14e9e0 God mode (p49 row 0), 0x14e9e4 No ragdoll (p205 row 2), 0x14ea2c Super jump (p206 row 0),
 *   0x158920 Super punch (p223 row 12), 0x158924 Explosive punch (p223 row 14).
 * The melee trigger and impulse belong to those two Melee rows (weapon_menu.c), not to Hulk. */
static int32_t *const kHulkWords[5] = {
    &g_selfGod,
    &g_selfNoRagdoll,
    &g_selfSuperJump,
    &g_weapon.superPunch,
    &g_weapon.explosivePunch,
};
static uint32_t s_hulk_owned;     /* v0.6 word 0x182d24 */
static uint32_t s_hulk_last_want; /* v0.6 word 0x182d28 */

uint32_t self_powers_hulk_step(int32_t *const words[5], uint32_t *owned, uint32_t *last_want, int32_t hulk)
{
    const uint32_t want = hulk == 0 ? 0u : 0x1fu; /* 0x99708..0x99713: pushq $0x1f, cleared when the word is 0 */
    const uint32_t changed = *last_want ^ want;   /* 0x9971f */
    unsigned i;
    for (i = 0; i < 5; ++i) {
        const uint32_t bit = 1u << i;
        if ((*owned & bit) != 0 && *words[i] == 0) *owned &= ~bit; /* 0x99736..0x9974a: switched off elsewhere */
        if ((changed & bit) == 0) continue;                         /* 0x99751 */
        if ((want & bit) != 0) {
            if (*words[i] != 0) continue;                           /* 0x9975b..0x99762: already on, not ours */
            *words[i] = 1;                                          /* 0x99764 */
            *owned |= bit;                                          /* 0x9976b */
        } else {
            if ((*owned & bit) == 0) continue;                      /* 0x99774 */
            *words[i] = 0;                                          /* 0x99779 */
            *owned &= ~bit;                                         /* 0x99783 */
        }
    }
    *last_want = want;                                               /* 0x9979c */
    return *owned;
}

/* ---- Ghost rider (v0.6 p80 row 9, toggle word 0x182c54): handlers, runtime = v0.6 image offset + 0x400000 ---- */
#define H_PTFX_BONE_INDEX 0x6f69dd0u   /* tsv _0x3893EDB145357016; (Entity, bone hash) -> int; 3 slots, v0.6 0x9b882 */
#define H_PTFX_LOOPED 0x6f50510u       /* tsv _0x4F8D9BFB6F7973B3; 14 slots, int handle in the result, v0.6 0x9b8ce */
#define H_PTFX_REMOVE 0x6f4e940u       /* tsv _0x863676D6BA6A670A; 2 slots {handle, 0}, v0.6 0x9b977 */
#define H_PTFX_ASSET_READY 0x70d25f0u  /* tsv _0x6EC70A299A448D0D; 2 slots, low bit of the result, v0.6 0x9b99a */
#define H_PTFX_ASSET_SELECT 0x6f4f880u /* tsv _0x3DCB22ED5EF24F80; 2 slots, v0.6 0x9b9b1 */
#define H_PTFX_EXISTS 0x6f4eaa0u       /* tsv _0x9E1770D5622A500A; 2 slots, low bit of the result, v0.6 0x9deb1 */
#define H_PTFX_TINT 0x6f4f140u         /* tsv _0x9E39EF33DC678603; 5 slots {handle, r, g, b, 0}, v0.6 0x9bacb */
#define SP_PTFX_ASSET_REQUEST 0x70d2140u /* tsv _0x43F2B1700D4DCAC4; 2 slots; v0.6 .text 0x9b9ac (mov imm, %eax) */
#define SP_CONTEXT_FN 0x2cd14d0u         /* direct call, already a runtime address; v0.6 .text 0x9b836 (mov imm, %eax) */
#define K_PTFX_CORE 0xb7b61ed2u          /* particle asset hash; v0.6 .text 0x993c4 (mov imm, %edx) */
#define K_FIRE_FX 0x64c8155au            /* loop hash 1 "Fire"; v0.6 .text 0x993bf (mov imm, %esi) */
#define K_SCALE_UNIT 0.1f                /* .rodata 0xd39a0: scale = FX scale slider x 0.1 (0x992f2..0x9931d) */

/* .rodata 0xfbd20: the first three bone hashes; the loop walks 0, 4 and 8 (0x993ac). */
static const uint32_t kPedBones[3] = {0x34c53e77u, 0xb35aba83u, 0xa49bbd43u};
/* .rodata 0x10224c: RGB of the loop colours Red, Green, Blue, Purple, Gold; 6 is the rainbow wave. */
static const uint8_t kColours[5][3] = {{255, 25, 25}, {25, 255, 50}, {25, 80, 255}, {180, 25, 255}, {255, 190, 25}};

typedef struct {
    FxEntity ped;      /* the ped of the stored key (v0.6 mixes the ped object into the key, 0x99375) */
    int32_t scale;     /* the FX scale slider (0x992d7, shifted 0x30) */
    int32_t colour;    /* the loop colour (0x992dd, shifted 0x38) */
    int active;        /* the key is nonzero: Ghost rider is on and there is a player ped */
    uint32_t ids[4];   /* v0.6 group record at 0x182c88: the key, then four handles at 0x182c90 */
} SpGroup;
static SpGroup s_flame;     /* v0.6 group 1 */
static uint32_t s_frame;    /* stands in for the v0.6 frame counter 0x11a348 */

static int same_ped(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static int context_ready(void)
{
    /* (*(code *)0x2cd14d0)() at 0x9b843, 0x9def6 and 0x995f1: the game is ready for particle calls. */
    return fx_call(SP_CONTEXT_FN, 0, 0) != 0;
}

static void rainbow(uint32_t phase, uint32_t rgb[3])
{
    /* FUN_0019bb39 (.text 0x9bb39..0x9bb89): a 180-step triangle wave, each channel 60 steps later. */
    uint32_t t = phase;
    unsigned i;
    for (i = 0; i < 3; ++i) {
        const uint32_t rem = t % 180u;
        rgb[i] = (rem < 90u ? rem : 180u - rem) * 255u / 90u;
        t += 60u;
    }
}

static void tint(int32_t id)
{
    /* FUN_0019b9ca (.text 0x9b9ca..0x9bae0): only a positive handle and a chosen loop colour. */
    uint32_t rgb[3] = {0, 0, 0};
    unsigned c, i;
    uint64_t args[5];
    if (id <= 0) return;                                        /* 0x9b9ca..0x9b9cc */
    c = (unsigned)(uint32_t)gParticlesLoopColour;
    if (c == 0 || c > 6) return;                                /* 0x9b9d2..0x9b9d9 */
    if (c == 6) {
        rainbow(s_frame, rgb);                                  /* 0x9b9f2..0x9ba11 */
    } else {
        for (i = 0; i < 3; ++i) rgb[i] = kColours[c - 1][i];    /* 0x9ba21..0x9ba57 */
    }
    args[0] = (uint64_t)(uint32_t)id;
    for (i = 0; i < 3; ++i) args[1 + i] = fx_float((float)rgb[i] / 255.0f); /* 0x9ba6c..0x9baa0 */
    args[4] = 0;                                                /* 0x9babb */
    fx_native(H_PTFX_TINT, args, 5, 0);                         /* 0x9bac8..0x9bad3 */
}

static int assets(uint32_t hash)
{
    /* FUN_0019b991 (.text 0x9b991..0x9b9c9) through FUN_0015d01a: 2 slots, the low bit of the result. */
    const uint64_t args[] = {hash, 0};
    uint64_t out[4];
    int ready;
    fx_native(H_PTFX_ASSET_READY, args, 2, out);                /* 0x9b99a..0x9b9a2 */
    ready = (out[0] & 1u) != 0;
    fx_native(ready ? H_PTFX_ASSET_SELECT : SP_PTFX_ASSET_REQUEST, args, 2, 0); /* 0x9b9ac..0x9b9bd */
    return ready;
}

static int32_t start_loop(uint32_t fx, FxEntity ent, uint32_t bone)
{
    /* FUN_0019b7db with looped = 1 (.text 0x9b87f..0x9b8f8): effect, entity, bone index or -1, a zero
     * transform, the scale at slot 8 and a zero tail; 14 slots. Returns the handle, 0 when nothing started. */
    uint64_t slots[14] = {fx, ent.slot[0], ent.slot[1], UINT64_MAX, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint64_t out[4];
    int32_t id;
    slots[8] = fx_float((float)gParticlesFxScale * K_SCALE_UNIT); /* 0x992f2..0x99327 */
    if (!context_ready()) return 0;                             /* 0x9b843..0x9b84b */
    if (bone != 0) {
        const uint64_t args[] = {ent.slot[0], ent.slot[1], bone};
        fx_native(H_PTFX_BONE_INDEX, args, 3, out);             /* 0x9b87f..0x9b88d */
        slots[3] = (uint64_t)(int64_t)(int32_t)out[0];          /* 0x9b892..0x9b896: movslq */
    }
    if (!assets(K_PTFX_CORE)) return 0;                         /* 0x9b8bc..0x9b8c3 */
    fx_native(H_PTFX_LOOPED, slots, 14, out);                   /* 0x9b8e4..0x9b8e7 */
    id = (int32_t)out[0];
    tint(id);                                                   /* 0x9b8f0..0x9b8f3 */
    return id;
}

static void remove_fx(uint32_t* id)
{
    /* FUN_0019b946 (.text 0x9b946..0x9b990): a positive handle is removed, then cleared. */
    if ((int32_t)*id > 0) {
        const uint64_t args[] = {*id, 0};
        fx_native(H_PTFX_REMOVE, args, 2, 0);                   /* 0x9b970..0x9b97f */
    }
    *id = 0;                                                    /* 0x9b984 */
}

/* FUN_0019de55 (.text 0x9de55..0x9df36) for group 1. Returns 1 when the caller starts the effects again:
 * the key changed (Ghost rider switched, another ped, another scale or loop colour), or the key held and
 * every 30th frame (group + frame) none of the handles is alive any more. The handles stay as they are
 * while the context is away, so they can still be removed later. */
static int group_restart(SpGroup* g, const SpGroup* want)
{
    const int same = want->active && g->active && same_ped(g->ped, want->ped) &&
                     g->scale == want->scale && g->colour == want->colour; /* 0x9de70..0x9de7d */
    unsigned i;
    if (same) {
        uint32_t alive = 0;
        if ((1u + s_frame) % 30u != 0u) return 0;               /* 0x9de7f..0x9de92 */
        for (i = 0; i < 4; ++i) {
            if ((int32_t)g->ids[i] > 0) {                       /* 0x9dea7..0x9deaf */
                const uint64_t args[] = {g->ids[i], 0};
                uint64_t out[4];
                fx_native(H_PTFX_EXISTS, args, 2, out);         /* 0x9deb1..0x9deb6 */
                alive |= (uint32_t)out[0] & 1u;                 /* 0x9debb: orl */
            }
        }
        if (alive != 0) return 0;                               /* 0x9dec3..0x9decd */
    }
    for (i = 0; i < 4; ++i)                                     /* 0x9dee9..0x9df01 */
        if ((int32_t)g->ids[i] > 0 && !context_ready()) return 0;
    for (i = 0; i < 4; ++i) remove_fx(&g->ids[i]);              /* 0x9df06..0x9df19 */
    *g = *want;                                                 /* 0x9df1d..0x9df20: the stored key */
    return g->active;                                           /* 0x9df23 */
}

static void flames(int have_ped, FxEntity ped)
{
    /* v0.6 .text 0x99366..0x993dc: three looped Fire effects on the player's bones. */
    SpGroup want;
    unsigned i;
    want.ped = have_ped ? ped : (FxEntity){{0, 0}};
    want.scale = gParticlesFxScale;
    want.colour = gParticlesLoopColour;
    want.active = g_selfGhostRider != 0 && have_ped;            /* 0x9936a..0x99383 */
    for (i = 0; i < 4; ++i) want.ids[i] = 0;
    if (group_restart(&s_flame, &want)) {
        for (i = 0; i < 3; ++i)                                 /* 0x993ac..0x993da */
            s_flame.ids[i] = (uint32_t)start_loop(K_FIRE_FX, want.ped, kPedBones[i]);
    }
    /* 0x995b6..0x995dd and 0x99881..0x998ca: the rainbow loop colour recolours every attached effect each
     * third frame. */
    if (gParticlesLoopColour == 6 && s_frame % 3u == 0u) {
        for (i = 0; i < 4; ++i) tint((int32_t)s_flame.ids[i]);
    }
}

/* ---- the engine fire flag: FUN_0019df37 (.text 0x9df37..0x9e054), called from .text 0x996a6..0x996fd ---- */
#define H_FIRE_GET 0x6f5df30u     /* tsv _0x05EF7715930F2528; 2 slots {ped}, flag byte in the result; v0.6 0x9dfbd */
#define H_FIRE_SET 0x6f5ea90u     /* tsv _0x9076F4470511F663; 4 slots {ped, value, 0}; v0.6 0x9e03f */
#define SP_RESOLVE_FN 0xaccc70u   /* GAME_ENTITY_FROM_HANDLE, the tail call of FUN_0015bae8; v0.6 .text 0x5baf5 (mov imm, %eax) */
#define K_FIRE_BIT 0x2u           /* .text 0x9e002 orl $0x2 and 0x9e005 andl $0x2; the restore keeps the rest (0x9dfd4 andl $0xfd) */

typedef struct {
    int owned;          /* v0.6 word 0x182cf8 */
    FxEntity ped;       /* v0.6 words 0x182ce8 / 0x182cf0 */
    uint32_t saved_bit; /* v0.6 word 0x182cfc: bit 1 as it was before this module set it */
} SpFire;
static SpFire s_fire;

static uintptr_t resolve(const FxEntity* e)
{
    /* FUN_0015bae8 (.text 0x5bae8..0x5bafe): a zero handle gives 0, otherwise the game function is tail-called
     * with the address of the two handle slots and answers the object pointer. */
    const uint64_t args[] = {(uintptr_t)&e->slot[0]};
    return fx_valid(*e) ? (uintptr_t)fx_call(SP_RESOLVE_FN, args, 1) : 0;
}

static void fire_flag(const FxEntity* ped, int on)
{
    uint64_t out[4] = {0, 0, 0, 0};
    uint64_t value;
    FxEntity target;
    if (on && !s_fire.owned) {
        /* light: read the flags, remember bit 1, set it (0x9dfdf..0x9e026) */
        const uint64_t args[] = {ped->slot[0], ped->slot[1]};
        fx_native(H_FIRE_GET, args, 2, out);                    /* 0x9dfbd..0x9dfc5 */
        s_fire.saved_bit = (uint32_t)out[0] & K_FIRE_BIT;       /* 0x9e000..0x9e00b */
        value = ((uint32_t)out[0] | K_FIRE_BIT) & 0xffu;        /* 0x9e002..0x9e008 */
        s_fire.ped = *ped;                                      /* 0x9e011..0x9e01f */
        s_fire.owned = 1;                                       /* 0x9e026 */
        target = *ped;
    } else if (s_fire.owned && !on) {
        /* release: only a ped that still exists is written (0x9df71..0x9dfdd) */
        const uint64_t args[] = {s_fire.ped.slot[0], s_fire.ped.slot[1]};
        s_fire.owned = 0;                                       /* 0x9df8e */
        if (!resolve(&s_fire.ped)) return;                      /* 0x9dfa4..0x9dfac */
        fx_native(H_FIRE_GET, args, 2, out);                    /* 0x9dfbd..0x9dfc5 */
        value = (uint64_t)s_fire.saved_bit | (out[0] & 0xfdu);  /* 0x9dfca..0x9dfdd */
        target = s_fire.ped;
    } else {
        return; /* owned and still wanted, or off and never lit (0x9df71..0x9df80) */
    }
    {
        const uint64_t args[] = {target.slot[0], target.slot[1], value, 0};
        fx_native(H_FIRE_SET, args, 4, out);                    /* 0x9e030..0x9e044 */
    }
}

static void fire(int have_ped, FxEntity ped)
{
    const int body = gParticlesLoopedBodyFx;
    int on;
    if (!have_ped) ped = (FxEntity){{0, 0}};
    /* 0x996a6..0x996c9: the lit ped is no longer the player: release it where it is */
    if (s_fire.owned && !same_ped(s_fire.ped, ped)) fire_flag(&s_fire.ped, 0);
    if (!have_ped) return;                                      /* 0x996ce */
    /* 0x996d3..0x996f5: the Fire (1) and Bonfire (7) body loops light the ped as well */
    on = body == 1 || body == 7 || g_selfGhostRider != 0;
    fire_flag(&ped, on);                                        /* 0x996f9..0x996fd */
}

void self_powers_tick(void)
{
    (void)self_powers_hulk_step(kHulkWords, &s_hulk_owned, &s_hulk_last_want, g_selfHulk);
    self_powers_ghost_tick();
}

void self_powers_ghost_tick(void)
{
    FxEntity ped = {{0, 0}};
    const int body = gParticlesLoopedBodyFx;
    const int fire_wanted = g_selfGhostRider != 0 || body == 1 || body == 7;
    int held = s_fire.owned != 0;
    int have_ped;
    unsigned i;
    ++s_frame;
    for (i = 0; i < 4; ++i) held |= (int32_t)s_flame.ids[i] > 0;
    /* Gate of this port (v0.6 runs the whole of FUN_00199239 every tick): with nothing on and nothing
     * held there is no game call at all. */
    if (!fire_wanted && !held) return;
    have_ped = fx_player(&ped);
    flames(have_ped, ped);   /* 0x99366..0x993dc */
    fire(have_ped, ped);     /* 0x996a6..0x996fd; independent of Hulk */
}

int self_powers_fire_owned(void) { return s_fire.owned; }

void self_powers_flame_ids(uint32_t out[4])
{
    unsigned i;
    for (i = 0; i < 4; ++i) out[i] = s_flame.ids[i];
}

#ifdef SELF_POWERS_TEST
void self_powers_reset(void)
{
    s_hulk_owned = 0;
    s_hulk_last_want = 0;
    s_frame = 0;
    s_fire.owned = 0;
    s_fire.ped = (FxEntity){{0, 0}};
    s_fire.saved_bit = 0;
    s_flame.ped = (FxEntity){{0, 0}};
    s_flame.scale = s_flame.colour = s_flame.active = 0;
    for (unsigned i = 0; i < 4; ++i) s_flame.ids[i] = 0;
}
#endif
