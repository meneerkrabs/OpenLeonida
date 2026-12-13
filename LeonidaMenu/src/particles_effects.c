#include "particles_menu.h"
#include "self_menu.h" /* g_selfGhostRider: Self > Abilities > Ghost rider forces the wheel trail (below) */
#include "fx.h"

/* v0.6 .rodata: paired effect/bank hashes at 0x101f90, bones at 0xfbd20,
 * loop hashes at 0x101fdc. Refs: 0x95a25..0x95a61 and 0x95af3..0x95b05. */
static const uint32_t shots[][2] = {
    {0x9ba6bac9, 0x4f527c3c}, {0x09830d19, 0x4f527c3c}, {0xa52e7514, 0x4f527c3c},
    {0xa2657aa3, 0xa2d6e714}, {0xa0dba305, 0x48f634ad}, {0x52c2791f, 0x4f527c3c},
    {0xfb7a55d2, 0x48f634ad}, {0x4f45b437, 0x4f527c3c}, {0xdd288fca, 0x48f634ad},
};
static const uint32_t bones[] = {0x34c53e77, 0xb35aba83, 0xa49bbd43, 0xafce3373, 0};
static const uint32_t loops[] = {
    0, 0x64c8155a, 0xa6d6f37d, 0x0d2b8d34, 0x7fef5e0d, 0x50d6a685, 0x00b7c342, 0x5e2416ba,
    0x343de174, 0x227cfee9, 0xfe210761, 0x209703ca, 0xc4ae8add, 0x02873fc5, 0xcd96c2df, 0x4aafed8f,
};
static const uint8_t colours[][3] = {{255,25,25}, {25,255,50}, {25,80,255}, {180,25,255}, {255,190,25}};
static uint32_t placed[8], next_placed;
static FxEntity last_aimed;

static uint32_t game_ms(void)
{
    /* native_handlers.tsv:3280 _GET_GAME_TIMER_SECONDS; eboot 0x6fc640f
     * reads this u32 millisecond counter before dividing by 1000. The UI
     * needs tenths of a second, so read the undivided counter via fx.h. */
    return fx_read32(0xeb99610);
}

static int assets(uint32_t hash)
{
    uint64_t out[4];
    const uint64_t args[] = {hash};
    /* FUN_0019b991, 0x9b9a2 / 0x9b9bd: check bank, select if ready, otherwise request. */
    fx_native(0x70d25f0, args, 1, out);
    const int ready = (out[0] & 1) != 0;
    fx_native(ready ? 0x6f4f880 : 0x70d2140, args, 1, 0);
    return ready;
}

static int context_ready(void)
{
    /* Direct, already-runtime call at 0x95aa1 / 0x9b843 (unlike offsets
     * passed through 0x5b9cf). Same callee at eboot runtime 0x6f4f0c2. */
    return fx_call(0x2cd14d0, 0, 0) != 0;
}

static FxEntity vehicle_for(FxEntity player)
{
    /* FUN_0019b73a @ 0x9b7b4: (player lo, hi, includeLast=0). */
    const uint64_t args[] = {player.slot[0], player.slot[1], 0};
    uint64_t out[4];
    fx_native(0x6eeeb50, args, 3, out);
    return (FxEntity){{out[0], out[1]}};
}

static uintptr_t resolve(FxEntity ent)
{
    /* FUN_0015bae8 @ 0x5baea: resolve the address of the two-slot handle. */
    const uint64_t args[] = {(uintptr_t)ent.slot};
    return fx_valid(ent) ? fx_call(0xaccc70, args, 1) : 0;
}

static void sample_aim(void)
{
    /* FUN_0013e60e @ 0x3f96e: invoke 0x6c84830 using .data.rel.ro
     * 0xbe3a0 (player index 0, writable two-slot entity pointer). Save
     * only a successful hit with a resolvable handle, not a miss. */
    FxEntity hit = {{0, 0}};
    uint64_t out[4];
    const uint64_t args[] = {0, (uintptr_t)&hit};
    fx_native(0x7084830, args, 2, out);
    if ((out[0] & 1) && resolve(hit)) last_aimed = hit;
}

static int64_t bone_for(FxEntity ent, uint32_t hash)
{
    if (!hash) return -1;
    /* FUN_0019b7db @ 0x9b88d: (entity lo, hi, bone hash), signed int32 result. */
    uint64_t out[4];
    const uint64_t args[] = {ent.slot[0], ent.slot[1], hash};
    fx_native(0x6f69dd0, args, 3, out);
    return (int32_t)out[0];
}

static int one_shot(void)
{
    const uint32_t index = (uint32_t)gParticlesOneShotFx;
    const uint32_t bone = (uint32_t)gParticlesOneShotOn;
    const unsigned target = (unsigned)gParticlesOneShotTarget;
    const int scale = gParticlesFxScale;
    FxEntity ent;
    if (index >= sizeof shots / sizeof *shots || bone >= sizeof bones / sizeof *bones ||
        scale < 2 || scale > 30 || target > 2 || !fx_player(&ent) || !context_ready()) return 0;
    if (target == 1) {
        sample_aim();
        ent = last_aimed;
        if (!resolve(ent)) return 0;
    } else if (target == 2) {
        ent = vehicle_for(ent);
        if (!fx_valid(ent)) return 0;
    }
    const int64_t bone_index = bone_for(ent, bones[bone]);
    if (!assets(shots[index][1])) return 0;
    /* FUN_0019b7db @ 0x9b8e7: hash, entity, bone index, zero transform,
     * scale at slot 8, tail zero. shapes.json counts 12 contiguous slots;
     * retain v0.6's 14-slot backing: eboot 0x6f5103b also reads slot 13.
     * eboot 0x6f50fe7 tests only the sign of arg_count. No success result
     * (eboot 0x6f51055 writes zero): return means submitted. */
    const uint64_t slots[14] = {shots[index][0], ent.slot[0], ent.slot[1], (uint64_t)bone_index,
                                0, 0, 0, 0, fx_float((float)scale * 0.1f)};
    fx_native(0x6f50fe0, slots, 12, 0);
    return 1;
}

static void remove(uint32_t* handle)
{
    if ((int32_t)*handle <= 0) return;
    /* FUN_0019b946 @ 0x9b97f: positive handle, trailing zero unused by
     * eboot 0x6f4e960..0x6f4e9d9. shapes.json counts only the handle. */
    const uint64_t slots[] = {*handle};
    fx_native(0x6f4e940, slots, 1, 0);
    *handle = 0;
}

static float bits_float(uint32_t bits)
{
    union { uint32_t i; float f; } u = {.i = bits};
    return u.f;
}

static int placement_position(FxEntity player, FxVec3* out)
{
    /* FUN_0015bae8 @ 0x5baea resolves a pointer to the two Entity slots
     * through GAME_ENTITY_FROM_HANDLE (0xaccc70; also teleport.c warp_tick).
     * FUN_001959e2 @ 0x95ac2..0x95b0f passes local (0, 1.5, -0.95)
     * to FUN_0015b296. Its matrix columns, translation and packed XY
     * origins are read at 0x5b296..0x5b31c. The X-column term is zero. */
    const uint64_t args[] = {(uintptr_t)player.slot};
    const uintptr_t object = fx_call(0xaccc70, args, 1);
    if (!object) return 0;
    const float y = 1.5f * (1.0f + bits_float(fx_read32(object + 0x5c)));
    const float z = -0.95f * (1.0f + bits_float(fx_read32(object + 0x6c)));
    const uint32_t packed = fx_read32(object + 0x7c);
    const float x_origin = (float)(int16_t)packed * 32.0f + bits_float(fx_read32(object + 0x70));
    const float y_origin = (float)(int16_t)(packed >> 16) * 32.0f + bits_float(fx_read32(object + 0x74));
    out->x = (x_origin + y * bits_float(fx_read32(object + 0x50))) + z * bits_float(fx_read32(object + 0x60));
    out->y = (y_origin + y * bits_float(fx_read32(object + 0x54))) + z * bits_float(fx_read32(object + 0x64));
    out->z = (bits_float(fx_read32(object + 0x78)) + y * bits_float(fx_read32(object + 0x58))) +
             z * bits_float(fx_read32(object + 0x68));
    return 1;
}

static void tint(uint32_t handle, unsigned colour, uint32_t phase)
{
    if (!handle || !colour || colour > 6) return;
    unsigned rgb[3];
    for (unsigned i = 0; i < 3; ++i) {
        if (colour == 6) {
            /* FUN_0019bb39: 180-step triangle wave with 60-step offsets. */
            unsigned p = (phase + 60 * i) % 180;
            rgb[i] = (p < 90 ? p : 180 - p) * 255 / 90;
        } else {
            rgb[i] = colours[colour - 1][i];
        }
    }
    /* FUN_0019b9ca @ 0x9bad3: handle, RGB divided by 255. The fifth
     * v0.6 argument is zero and unused by eboot 0x6f4f162..0x6f4f17d. */
    const uint64_t args[] = {handle, fx_float((float)rgb[0] / 255.0f),
                            fx_float((float)rgb[1] / 255.0f), fx_float((float)rgb[2] / 255.0f)};
    fx_native(0x6f4f140, args, 4, 0);
}

static int place(void)
{
    const uint32_t index = (uint32_t)gParticlesPlaceLoopedFxHere;
    const uint32_t colour = (uint32_t)gParticlesLoopColour;
    const int scale = gParticlesFxScale;
    FxEntity player;
    FxVec3 pos;
    if (!index || index >= sizeof loops / sizeof *loops || scale < 2 || scale > 30 ||
        !fx_player(&player) || !context_ready() || !placement_position(player, &pos) || !assets(0xb7b61ed2)) return 0;
    uint64_t out[4];
    uint32_t* handle = &placed[next_placed & 7];
    remove(handle);
    /* FUN_001959e2 @ 0x95ba1: effect hash, player position, zero rotation,
     * scale at slot 5, flags zero. shapes.json counts 9 contiguous slots;
     * retain the 11-slot v0.6 backing because eboot 0x6f4f085 reads slot 10.
     * 0x6f4f04e uses arg_count only as a sign check. */
    const uint64_t slots[11] = {loops[index], fx_xy(pos.x, pos.y), fx_float(pos.z), 0, 0,
                                fx_float((float)scale * 0.1f)};
    fx_native(0x6f4f030, slots, 9, out);
    if ((int32_t)out[0] <= 0) return 0;
    *handle = (uint32_t)out[0];
    ++next_placed;
    tint(*handle, colour, colour == 6 ? (game_ms() / 100) * 3 : 0);
    return 1;
}

int particles_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (action != 58) return 0;
    if (page == PARTICLES_PAGE_84 && arg == 1281) return one_shot();
    if (page != PARTICLES_PAGE_156) return 0;
    if (arg == 1288) return place();
    if (arg != 1289 || !context_ready()) return 0;
    for (unsigned i = 0; i < sizeof placed / sizeof *placed; ++i) remove(&placed[i]);
    next_placed = 0;
    return 1;
}

/* Independently owned handle groups: body, wheel trail, aimed, vehicle.
 * v0.6 FUN_00199239 @ 0x9935b/0x99470 and the paths through FUN_0019de55.
 * Compare the two-slot handle directly, not the original XOR cache key. */
static struct Attached {
    FxEntity ent;
    unsigned effect, colour;
    int scale;
    uint32_t handles[4];
} attached_fx[4];
static uint32_t tick_count;

static void attached_tick(unsigned group, FxEntity ent, unsigned effect, const uint32_t* bone,
                          unsigned count, int scale, unsigned colour, uint32_t phase, int rainbow_update)
{
    struct Attached* s = &attached_fx[group];
    if (!fx_valid(ent) || effect >= sizeof loops / sizeof *loops || scale < 2 || scale > 30) effect = 0;
    const int changed = effect != s->effect || (effect &&
        (s->ent.slot[0] != ent.slot[0] || s->ent.slot[1] != ent.slot[1] || s->scale != scale || s->colour != colour));
    if (changed) {
        for (unsigned i = 0; i < count; ++i) remove(&s->handles[i]);
        s->ent = ent;
        s->effect = effect;
        s->scale = scale;
        s->colour = colour;
    }
    if (!effect) return;
    for (unsigned i = 0; i < count; ++i) {
        if (s->handles[i] && (tick_count + group) % 30 == 0) {
            /* FUN_0019de55 @ 0x9deb6: (positive handle), low result reports alive. */
            uint64_t out[4];
            const uint64_t args[] = {s->handles[i]};
            fx_native(0x6f4eaa0, args, 1, out);
            if (!(out[0] & 1)) s->handles[i] = 0;
        }
        if (s->handles[i]) continue;
        const int64_t index = bone_for(ent, bone ? bone[i] : 0);
        if (!assets(0xb7b61ed2)) break;
        /* FUN_0019b7db @ 0x9b8ce..0x9b8f3: same slots as one-shot, but
         * this native returns a handle. eboot 0x6f5056b reads slot 13;
         * 0x6f50517 tests only the sign of arg_count (shapes.json: 12). */
        const uint64_t slots[14] = {loops[effect], ent.slot[0], ent.slot[1], (uint64_t)index,
                                    0, 0, 0, 0, fx_float((float)scale * 0.1f)};
        uint64_t out[4];
        fx_native(0x6f50510, slots, 12, out);
        if ((int32_t)out[0] <= 0) continue;
        s->handles[i] = (uint32_t)out[0];
        if (!rainbow_update) tint(s->handles[i], colour, phase);
    }
}

void particles_effects_tick(void)
{
    static uint32_t last_repeat, last_rainbow = UINT32_MAX;
    static int repeating;
    const unsigned body = (unsigned)gParticlesLoopedBodyFx;
    /* v0.6 0x993dc..0x993e8: Ghost rider (Self > Abilities, word 0x182c54) forces the wheel trail to Fire
     * (loop 1); the "Car wheel trail" choice is read only while that toggle is off. */
    const unsigned wheels = g_selfGhostRider ? 1u : (unsigned)gParticlesCarWheelTrail;
    const unsigned aimed = (unsigned)gParticlesLoopedOnLastAimed;
    const unsigned car = (unsigned)gParticlesLoopedOnMyVehicle;
    const unsigned colour = (unsigned)gParticlesLoopColour;
    const unsigned interval = (unsigned)gParticlesRepeatEveryS;
    const int repeat = gParticlesRepeatOneShot && interval >= 2 && interval <= 50;
    if (!repeat) repeating = 0;
    const int track_aim = aimed || gParticlesOneShotTarget == 1;
    if (!track_aim) last_aimed = (FxEntity){{0, 0}};
    if (!(body || wheels || track_aim || car || repeat || (colour == 6 && next_placed) ||
          attached_fx[0].effect || attached_fx[1].effect || attached_fx[2].effect || attached_fx[3].effect)) return;
    if (!context_ready()) return; /* Keep handles for cleanup when context returns. */
    FxEntity player = {{0, 0}}, vehicle = {{0, 0}}, aim = {{0, 0}};
    const int has_player = fx_player(&player);
    if (has_player && (wheels || car)) vehicle = vehicle_for(player);
    ++tick_count;
    if (has_player && track_aim) {
        if (tick_count % 5 == 1 || !fx_valid(last_aimed)) sample_aim();
        if (aimed && resolve(last_aimed)) aim = last_aimed;
    } else if (!has_player) {
        last_aimed = (FxEntity){{0, 0}};
    }
    const uint32_t now = (repeat || colour == 6) ? game_ms() : 0;
    const uint32_t rainbow = now / 100;
    const uint32_t phase = rainbow * 3;
    /* FUN_00199239 @ 0x99455: wheel bone table in .rodata 0xd44c0. */
    static const uint32_t wheel_bones[] = {0xc5632281, 0x07f7a965, 0x6512e1d6, 0x638be088};
    const int scale = gParticlesFxScale;
    const int rainbow_update = colour == 6 && rainbow != last_rainbow;
    attached_tick(0, player, body, 0, 1, scale, colour, phase, rainbow_update);
    attached_tick(1, vehicle, wheels, wheel_bones, 4, scale, colour, phase, rainbow_update);
    attached_tick(2, aim, aimed, 0, 1, scale, colour, phase, rainbow_update);
    attached_tick(3, vehicle, car, 0, 1, scale, colour, phase, rainbow_update);
    if (rainbow_update) {
        /* FUN_00199239 rainbow loop recolours every 3 or 6 frames;
         * use 100 ms so the rate is independent of the menu's frame rate. */
        for (unsigned i = 0; i < 8; ++i) tint(placed[i], 6, phase);
        for (unsigned i = 0; i < 4; ++i)
            for (unsigned j = 0; j < 4; ++j) tint(attached_fx[i].handles[j], 6, phase);
    }
    last_rainbow = colour == 6 ? rainbow : UINT32_MAX;
    if (repeat) {
        /* FUN_00199239 repeat path: v0.6 tenths are 3/6 frames each. */
        if (!repeating || now - last_repeat >= interval * 100) {
            if (repeating) (void)one_shot();
            last_repeat = now;
            repeating = 1;
        }
    }
}
