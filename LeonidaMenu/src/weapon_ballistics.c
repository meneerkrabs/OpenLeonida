#include "weapon_ballistics.h"
#include "weapon_gameplay.h"
#include "weapon_menu.h"

#define W_SHOOTING 0x70392e0u /* TSV 1326, 2 slots; v0.6 .text 0x19183..0x191b3 */
/* v0.6 .text 0x98983..0x989bf, ordinary absolute call (not a native image offset).
 * Local retail eboot 0x1ed7be0..0x1ed7cdb: inspects EDI as a hash, returns a pointer or zero in RAX.
 * shapes.json marks the rebased 0x22d7be0 as fragment; that address is NOT called. */
#define W_LOOKUP 0x1ed7be0u
#define W_PROJECTILE 0x6fc89d0u /* TSV 1468, shapes 12; v0.6 FUN_0019cf1d .text 0x9cf1d..0x9cf90 */
#define W_EXPLOSION 0x6f54b00u /* TSV 3994, shapes 9; v0.6 FUN_0019d17a .text 0x9d17a..0x9d1c6 */
#define W_VISIBLE 0x718aa10u /* TSV 40, shapes 5; v0.6 .text 0x96268..0x9629c */
#define AIRSTRIKE_ASSET 0x1fef3cbdu /* v0.6 .text 0x98988 / 0x989d7 */

typedef struct {
    FxEntity owner;
    FxVec3 pos;
    uint32_t frame;
    int pending;
} Airstrike;

static Airstrike strike;
static FxEntity hidden;

static int same_ped(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static void airstrike_tick(FxEntity ped, uint32_t frame, int blocked)
{
    if (!g_weapon.airstrikeGun || !fx_valid(ped) || !same_ped(strike.owner, ped)) strike.pending = 0;
    if (!g_weapon.airstrikeGun || !fx_valid(ped)) return;
    if (strike.pending) {
        /* v0.6 .text 0x9718a..0x971c4: type-0 explosion after 15 counted frames (30 at high FPS).
         * Here the start frame counts once without the legacy odd-frame sentinel. Tail slots: .rodata 0xd3d20. */
        if (frame - strike.frame < 14) return;
        const FxVec3 p = strike.pos;
        const uint64_t args[9] = {ped.slot[0], ped.slot[1], fx_xy(p.x,p.y), fx_float(p.z),
                                  0, fx_float(1.0f), 1, 0, 0};
        fx_native(W_EXPLOSION, args, 9, 0);
        strike.pending = 0;
        return;
    }
    if (blocked) return;
    uint64_t out[4];
    fx_native(W_SHOOTING, ped.slot, 2, out);
    FxVec3 origin, p;
    /* Real detected shots only. Reuse the completed camera trace from the v0.6 explosive path;
     * the original Gun modes dispatcher also shares additional aim and shot-simulation state. */
    if (!(out[0] & 1u) || !fx_coords(ped, &origin) || !weapon_gameplay_camera_hit(ped, &p)) return;
    const float x = origin.x-p.x, y = origin.y-p.y, z = origin.z-p.z;
    if (!(x*x + y*y + z*z > 100.0f)) return; /* v0.6 .text 0x9895b..0x98968, .rodata 0xd3a7c */
    const uint64_t asset[1] = {AIRSTRIKE_ASSET};
    if (fx_call(W_LOOKUP, asset, 1)) {
        /* v0.6 .text 0x9897b..0x989dc, .rodata 0xd3870 = +40 m; the helper sets all 12 slots. */
        const uint64_t args[12] = {fx_xy(p.x,p.y), fx_float(p.z+40.0f), fx_xy(p.x,p.y), fx_float(p.z),
                                   100, 1, AIRSTRIKE_ASSET, ped.slot[0], ped.slot[1], 1, fx_float(-1.0f), 1};
        fx_native(W_PROJECTILE, args, 12, 0);
    }
    /* v0.6 .text 0x989e1..0x98a07 arms the fallback even when the lookup produced no entry. */
    strike.owner = ped;
    strike.pos = p;
    strike.frame = frame;
    strike.pending = 1;
}

static void send_visibility(FxEntity ped, int visible)
{
    const uint64_t args[5] = {ped.slot[0], ped.slot[1], (uint64_t)visible, 0, 0};
    /* Eboot 0x718aa52..0x718aa91 resolves the handle and validates the object before writing. */
    fx_native(W_VISIBLE, args, 5, 0);
}

static void visibility_tick(FxEntity ped, uint32_t frame)
{
    if (fx_valid(hidden) && (!g_weapon.invisibleWeapon || (fx_valid(ped) && !same_ped(ped, hidden)))) {
        send_visibility(hidden, 1);
        hidden = (FxEntity){{0,0}};
    }
    if (!g_weapon.invisibleWeapon || !fx_valid(ped)) return;
    /* Refresh at the normal v0.6 cadence (.text 0x9624c..0x96259); track the prior ped so only our write is undone. */
    if (!fx_valid(hidden) || frame % 30 == 0) {
        send_visibility(ped, 0);
        hidden = ped;
    }
}

void weapon_ballistics_tick(uint32_t frame, int blocked)
{
    if (!g_weapon.airstrikeGun && !g_weapon.invisibleWeapon && !strike.pending && !fx_valid(hidden)) return;
    FxEntity ped = {{0,0}};
    if ((g_weapon.airstrikeGun || g_weapon.invisibleWeapon) && !fx_player(&ped)) ped = (FxEntity){{0,0}};
    airstrike_tick(ped, frame, blocked);
    visibility_tick(ped, frame);
}
