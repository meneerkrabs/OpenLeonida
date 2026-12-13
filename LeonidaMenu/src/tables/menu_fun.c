/* Fun Menu: every row of Leonida v0.6 pages 78 (root), 209-212 and 190, in the same
 * order and with the same type/action/arg, renumbered onto Open pages 60-65. Hand
 * written, same MenuItem layout as the generated tables (see menu_settings.c).
 *
 * Rows marked "effect: verified" have a v0.6 call-site reference and a host trace.
 * Rows still marked "effect: needs ..." name the missing game-side operation.
 *
 * Type 4 in v0.6 is a discrete choice list. Its option strings and the slider
 * min/max/step are the ones of the v0.6 menu image: each row record there is this MenuItem
 * plus a hash, and tools/v06_row_metadata.py reads it (output: parity/v06/row-metadata.json,
 * pages 78, 209-212, 190). Every list is static in v0.6 (.data.rel.ro); none is dynamic.
 *
 * v0.6 UFO effects uses dynamic page 35, list 3 (ELF descriptor at 0xd1838). */
#include "tables.h"
#include "fun_menu.h"

/* Choice lists of the v0.6 type-4 rows, in v0.6 order; the address is the names array in the
 * v0.6 image. Each ends in a 0 slot, so max = count - 1. */
/* v0.6 0xc7660, 4 options: p78 row 7 */
static const char* const kFunSlowMotion[] = {"Off", "75%", "50%", "25%", 0};
/* v0.6 0xc7680, 8 options: p78 row 8 */
static const char* const kFunLightAura[] = {"Off", "White", "Red", "Blue", "Green", "Rainbow", "Strobe", "Police", 0};
/* v0.6 0xce220, 4 options: p209 row 2 */
static const char* const kFunPedChaos[] = {"Off", "Riot", "Aggressive", "Purge", 0};
/* v0.6 0xce240, 3 options: p209 row 6 */
static const char* const kFunWaypointBlasts[] = {"Off", "Visible", "Invisible", 0};
/* v0.6 0xcea20, 3 options: p211 row 5 */
static const char* const kFunBloodGore[] = {"Game", "No blood", "Extra gore", 0};

const MenuItem kFunRoot[10] __attribute__((section(".table.kFunRoot"), used)) = {
    {1, 61, 0, 0, 0, "Chaos & zombies", 0, 0, 0, 0, 0, 0, 0},
    {1, 62, 0, 0, 0, "Nearby peds & vehicles", 0, 0, 0, 0, 0, 0, 0},
    {1, 63, 0, 0, 0, "Insanity", 0, 0, 0, 0, 0, 0, 0},
    {1, 64, 0, 0, 0, "World & sky", 0, 0, 0, 0, 0, 0, 0},
    {1, 65, 0, 0, 0, "Alien & UFO", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Effects", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Drunk mode", (int32_t *)&g_funDrunkMode, 0, 0, 0, 0, 0, 0}, /* effect: verified; v0.6 0x130dca.c @ 0x33566..0x337a1; test_drunk + test_drunk_stumble_abi_cadence_and_off */
    {4, 0, 0, 0, 0, "Slow motion", (int32_t *)&g_funSlowMotion, 0, 3, 0, 0, kFunSlowMotion, 0}, /* effect: verified; v0.6 0x195f54.c @ 0x961ae; test_slow_motion + test_runtime_wires_one_time_scale_writer */
    {4, 0, 0, 0, 0, "Light aura", (int32_t *)&g_funLightAura, 0, 7, 0, 0, kFunLightAura, 0}, /* effect: verified; v0.6 0x199239.c @ 0x99a4e; test_light_aura */
    {3, 0, 0, 0, 0, "Aura range m", (int32_t *)&g_funAuraRange, 1, 30, 1, 0, 0, 0}, /* effect: verified; v0.6 0x199239.c @ 0x99927..0x99a53; test_light_aura */
};

const MenuItem kFunChaos[13] __attribute__((section(".table.kFunChaos"), used)) = {
    {2, 0, 0, 0, 0, "Chaos mode", (int32_t *)&g_funChaosMode, 0, 0, 0, 0, 0, 0}, /* effect: needs ownership of the v0.6 event table (0x130dca.c:301-339), including restoration of only the selected event */
    {3, 0, 0, 0, 0, "Chaos every (s)", (int32_t *)&g_funChaosEvery, 5, 120, 5, 0, 0, 0}, /* effect: needs the same scheduler with proven tick-rate selection and timer reset on change (0x130dca.c:301-318) */
    {4, 0, 0, 0, 0, "Ped chaos", (int32_t *)&g_funPedChaos, 0, 3, 0, 0, kFunPedChaos, 0}, /* effect: needs readers of v0.6 menu global 0x153640 for all three active modes and Off restoration */
    /* effect: needs the action 45/1 consumer, weapon assignment ABI and protected-ped exclusions; dispatcher alone only posts the arg */
    {0, 0, 45, 0, 1, "Arm nearby peds", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Massacre", (int32_t *)&g_funMassacre, 0, 0, 0, 0, 0, 0}, /* effect: needs verified state save/restore (0x19a373.c) and alternating protected vehicle/ped selection (0x19d37b.c); not the nearby kill command */
    {2, 0, 0, 0, 0, "Jump-around", (int32_t *)&g_funJumpAround, 0, 0, 0, 0, 0, 0},
    {4, 0, 0, 0, 0, "Waypoint blasts", (int32_t *)&g_funWaypointBlasts, 0, 2, 0, 0, kFunWaypointBlasts, 0}, /* effect: needs waypoint/ground validation plus the protected-area filter of 0x19dad6.c before the 8-slot blast in 0x19d37b.c */
    {6, 0, 0, 0, 0, "Lightning", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs the full arg-2 branch at v0.6 0x12d17: aim/raycast failure handling and the exact visual/blast call order */
    {0, 0, 45, 0, 2, "Lightning strike (aim)", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Lightning storm", (int32_t *)&g_funLightningStorm, 0, 0, 0, 0, 0, 0}, /* effect: needs the tick reader of menu global 0x153648, including storm cadence, strike placement and Off behavior */
    {6, 0, 0, 0, 0, "Zombies", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Zombie mode", (int32_t *)&g_funZombieMode, 0, 0, 0, 0, 0, 0}, /* effect: needs the 0x130dca.c:419 zombie lifecycle: model readiness, owned spawn/AI and removal on Off */
    {3, 0, 0, 0, 0, "Zombies", (int32_t *)&g_funZombieCount, 1, 24, 1, 0, 0, 0}, /* effect: needs a verified live population cap/reconcile path for owned zombies (0x130dca.c:522-524) */
};

const MenuItem kFunNearby[18] __attribute__((section(".table.kFunNearby"), used)) = {
    {3, 0, 0, 0, 0, "Nearby radius (m)", (int32_t *)&g_funNearbyRadius, 5, 300, 5, 0, 0, 0}, /* effect: verified; v0.6 0x130dca.c @ 0x32513..0x3256f; test_nearby_radius */
    {6, 0, 0, 0, 0, "Nearby peds", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 45, 0, 5, "Kill nearby peds", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 45, 0, 6, "Explode nearby peds", 0, 0, 0, 0, 0, 0, 0},
    /* effect: ported by fun_extra.c; v0.6 FUN_00130dca VMA 0x32b85 -> FUN_0015e809 + 0x32eed follow-up */
    {0, 0, 45, 0, 7, "Nearby peds into the sky", 0, 0, 0, 0, 0, 0, 0},
    /* effect: ported by fun_extra.c; v0.6 FUN_00130dca VMA 0x32c9c -> FUN_00168a26 */
    {0, 0, 45, 0, 8, "Knock down nearby peds", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 45, 0, 9, "Set nearby peds on fire", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Everyone flees", (int32_t *)&g_funEveryoneFlees, 0, 0, 0, 0, 0, 0},
    /* effect: needs action 52/8 to resolve the nearest eligible ped within 30 m and the per-model outfit removal operation */
    {0, 0, 52, 0, 8, "Strip nearest ped (30 m)", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs action 52/11 to enumerate eligible peds and remove outfits without routing to the player-only outfit engine */
    {0, 0, 52, 0, 11, "Strip nearby peds", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Strip everyone (loop)", (int32_t *)&g_funStripLoop, 0, 0, 0, 0, 0, 0}, /* effect: needs the reader of v0.6 menu global 0x13cf10 and a bounded outfit update cycle with Off behavior */
    {6, 0, 0, 0, 0, "Nearby vehicles", 0, 0, 0, 0, 0, 0, 0},
    /* effect: ported by fun_extra.c; v0.6 FUN_00130dca VMA 0x32b0d, native 0x7192a70 */
    {0, 0, 45, 0, 10, "Explode nearby vehicles", 0, 0, 0, 0, 0, 0, 0},
    /* effect: verified; v0.6 0x130dca.c @ 0x32cff; test_launch */
    {0, 0, 45, 0, 11, "Launch nearby vehicles", 0, 0, 0, 0, 0, 0, 0},
    /* effect: verified; v0.6 0x130dca.c @ 0x32d8f; test_engines_tyres_alarms */
    {0, 0, 45, 0, 12, "Kill nearby engines", 0, 0, 0, 0, 0, 0, 0},
    /* effect: verified; v0.6 0x130dca.c @ 0x32b40; test_engines_tyres_alarms */
    {0, 0, 45, 0, 13, "Burst nearby tyres", 0, 0, 0, 0, 0, 0, 0},
    /* effect: verified; v0.6 0x130dca.c @ 0x32c8d; test_engines_tyres_alarms */
    {0, 0, 45, 0, 14, "Set off car alarms", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Disco lights", (int32_t *)&g_funDiscoLights, 0, 0, 0, 0, 0, 0}, /* effect: verified; v0.6 0x130dca.c @ 0x3414b..0x34189; test_disco */
};

const MenuItem kFunInsanity[6] __attribute__((section(".table.kFunInsanity"), used)) = {
    /* effect: ported by fun_extra.c; v0.6 FUN_00130dca VMA 0x31405 and 0x32e8b */
    {0, 0, 45, 0, 15, "Launch everything into the sky", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Launch everything (loop)", (int32_t *)&g_funLaunchLoop, 0, 0, 0, 0, 0, 0}, /* effect: ported by fun_extra.c; v0.6 FUN_00130dca VMA 0x3141a */
    {2, 0, 0, 0, 0, "Crazy traffic", (int32_t *)&g_funCrazyTraffic, 0, 0, 0, 0, 0, 0}, /* effect: verified; v0.6 0x130dca.c @ 0x347e7..0x348e4; test_crazy_traffic */
    {2, 0, 0, 0, 0, "Magnet mode", (int32_t *)&g_funMagnetMode, 0, 0, 0, 0, 0, 0}, /* effect: verified; v0.6 0x130dca.c @ 0x3482c..0x348cb; test_magnet */
    {2, 0, 0, 0, 0, "Pinball mode", (int32_t *)&g_funPinballMode, 0, 0, 0, 0, 0, 0}, /* effect: needs the object walk (.text 0x1002f..) and the tail of the v0.6 Forcefield machine, the tick call of fun_pinball_tick() and a console measurement; host: fun_pinball.c (gate, player stats, vehicle and ped push of the pinball path), test_fun_pinball.py */
    {4, 0, 0, 0, 0, "Blood & gore", (int32_t *)&g_funBloodGore, 0, 2, 0, 0, kFunBloodGore, 0}, /* effect: needs the tick call of fun_bloodgore_tick() and a console measurement; host: fun_bloodgore.c (v0.6 .text 0x34924..0x35110: four game fields, 32 tracked peds, Extra gore ring), test_fun_bloodgore.py */
};

const MenuItem kFunWorld[8] __attribute__((section(".table.kFunWorld"), used)) = {
    {2, 0, 0, 0, 0, "No gravity (nearby)", (int32_t *)&g_funNoGravity, 0, 0, 0, 0, 0, 0}, /* effect: needs identity-checked per-entity gravity snapshots and Off/out-of-range restoration (0x130dca.c:1366-1416) */
    {2, 0, 0, 0, 0, "Meteor shower", (int32_t *)&g_funMeteorShower, 0, 0, 0, 0, 0, 0}, /* effect: needs a verified object spawn and ownership contract for the launch/impact/expiry loop (0x130dca.c:1644-1777) */
    {2, 0, 0, 0, 0, "Fireworks", (int32_t *)&g_funFireworks, 0, 0, 0, 0, 0, 0}, /* effect: ported by fun_extra.c; v0.6 VMA 0x33845 -> FUN_0016c95b / 0x6f55d00 */
    {2, 0, 0, 0, 0, "Money rain", (int32_t *)&g_funMoneyRain, 0, 0, 0, 0, 0, 0}, /* effect: needs the pickup-specific consumer of the four-slot request queue (0x130dca.c:1779-1806 -> 0x1649b1.c), not a direct cash grant */
    {6, 0, 0, 0, 0, "Black hole", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Black hole", (int32_t *)&g_funBlackHole, 0, 0, 0, 0, 0, 0}, /* effect: needs entity eligibility and force dispatch for the bounded target cache (0x13831f.c:879-999) */
    {3, 0, 0, 0, 0, "Black hole strength", (int32_t *)&g_funBlackHoleStrength, 1, 10, 1, 0, 0, 0}, /* effect: needs the verified base/step formula (0x13831f.c:948-952) used by the same force consumer */
    {2, 0, 0, 0, 0, "Black hole follows aim", (int32_t *)&g_funBlackHoleAim, 0, 0, 0, 0, 0, 0}, /* effect: needs the camera ray, miss fallback and smoothing in 0x13831f.c:913-946 connected to the same target cache */
};

const MenuItem kFunAlien[8] __attribute__((section(".table.kFunAlien"), used)) = {
    {6, 0, 0, 0, 0, "Models", 0, 0, 0, 0, 0, 0, 0},
    /* effect: existing model change (pad.c case 16 -> kModels[618], "Ufo Abduction Cattle (F)") */
    {0, 0, 16, 0, 618, "Ufo Abduction Cattle", 0, 0, 0, 0, 0, 0, 0},
    /* effect: verified; v0.6 0x16a328.c @ 0x6a614..0x6a635; test_fun_alien_row */
    {0, 0, 50, 0, 2, "Back to my character", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "UFO", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Fly UFO", (int32_t *)&g_funFlyUfo, 0, 0, 0, 0, 0, 0}, /* effect: needs the fun_ufo_tick() call in the script tick (after veh_spawn_tick and teleport_tick), the Invisible row of self_effects.c reading fun_ufo_flight(), the Spooner delete paths asking fun_ufo_owns() and a console measurement; host: fun_ufo.c (v0.6 .text 0x597f..0x6ab2 and FUN_00164827: five states, spawner row 218, 14-slot attach under the hidden helicopter, 16-entry roster, teardown with the waiting slot g_vsOld), test_fun_ufo.py */
    {6, 0, 0, 0, 0, "Screen effects", 0, 0, 0, 0, 0, 0, 0},
    {1, 35, 0, 0, 3, "UFO effects", 0, 0, 0, 0, 0, 0, 0}, /* effect: verified; v0.6 0x19f705.c @ 0xa2840..0xa2862; test_ufo_effects_list */
    /* effect: existing post-effect clear (pad.c case 24) */
    {0, 0, 24, 0, 0, "Clear effect", 0, 0, 0, 0, 0, 0, 0},
};
