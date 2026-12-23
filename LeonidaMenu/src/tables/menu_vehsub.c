/* Vehicle Menu subpages of Leonida v0.6: Paint (p42), Extras (p81), Spawn Options Menu (p90), Stance & wheels
 * (p110) and Funny car (p177), hand written from the v0.6 dump in the same row order, with the same types and
 * action/argument pairs (parity/v06/rea/leonida06-menu-tree.txt lines 178-299 and the per-row dump of v0.6 p42,
 * p81, p90, p110, p177). Slider ranges, choice lists and defaults are the ones of the v0.6 menu image
 * (tools/v06_row_metadata.py --page 42/81/90/110/177; records 0xc3d40, 0xc7e90, 0xc98f0, 0xcb980, 0xcca30).
 *
 * Types follow the shared MenuItem layout: 0 = command (action runs on X), 1 = subpage, 2 = toggle on its own
 * global, 3 = slider (min/max/step, own global; flags = decimals shown), 4 = choice list (names, own global; a
 * non-zero action runs on X as well), 6 = header.
 *
 * Page ids: see vehsub_menu.h. The v0.6 page number is in the comment above each table.
 *
 * Effects: rows whose effect this port implements say "werkt" with the v0.6 evidence; the game calls themselves
 * are in vehsub_effects.c (through fx.h) and vehsub_game.c (the two game functions the open menu already calls
 * in hook_vehicle.inc). Every other row says "effect: needs" and what is missing; no game address is invented.
 */
#include "tables.h"
#include "vehsub_menu.h"
#include "globals.h" /* g_vsInside, g_vsReplace: the Spawn options the open Vehicle Menu (page 37) already has */

/* Choice lists of the v0.6 type-4 rows, in v0.6 order. The address is the names array in the v0.6 image; each
 * ends in a 0 slot, so max = count - 1 and names[max + 1] is the terminator. */
/* v0.6 0xc3d00, 7 options: p42 row 2 */
static const char* const kVehsubFinish[] = {"Gloss", "Metallic", "Matte", "Satin", "Matte metallic", "Satin metallic", "Chrome", 0};
/* v0.6 0xc7d50, 6 options: p81 row 7 */
static const char* const kVehsubCarWeapons[] = {"Off", "MG", "Grenade", "Rocket", "Flare", "Bombs (aircraft)", 0};
/* v0.6 0xc7d80, 7 options: p81 row 10 */
static const char* const kVehsubTrick[] = {"Kickflip", "Backflip", "Bunny hop", "360 spin", "Launch", "Front flip", "Slingshot", 0};
/* v0.6 0xc7dc0, 6 options: p81 row 11 */
static const char* const kVehsubSpeedLimiter[] = {"Off", "30 km/h", "50 km/h", "80 km/h", "120 km/h", "160 km/h", 0};
/* v0.6 0xc7df0, 5 options: p81 row 13 */
static const char* const kVehsubStunt[] = {"Off", "Wheelie", "Stoppie", "Two wheels L", "Two wheels R", 0};
/* v0.6 0xc7e20, 4 options: p81 row 16 */
static const char* const kVehsubIndicators[] = {"Off", "Hazards", "Left", "Right", 0};
/* v0.6 0xc7e40, 5 options: p81 row 19 */
static const char* const kVehsubSeeThrough[] = {"Off", "25 %", "50 %", "75 %", "90 %", 0};
/* v0.6 0xc7e70, 4 options: p81 row 24 */
static const char* const kVehsubCarry[] = {"Off", "Tow behind", "On my roof", "On the forks", 0};
/* v0.6 0xcb910, 14 options: p110 rows 22 and 23 */
static const char* const kVehsubLightTint[] = {
    "Stock", "None", "Red", "Smoked 30%", "Smoked 50%", "Smoked 70%", "Smoked 90%", "Blue", "Cyan", "Green", "Orange",
    "Pink", "Purple", "Yellow",
    0,
};
/* v0.6 0xcc9d0, 12 options: p177 row 0 */
static const char* const kVehsubDisguise[] = {
    "Bike ramp", "Bowling ramp", "Shipping container", "Giant tyre", "Hay bale", "Dumpster", "Sofa", "Piano",
    "Portable toilet", "Coffin", "Shopping cart", "Dinghy",
    0,
};

/* v0.6 p42: Paint. */
const MenuItem kVehsubPaint[11] __attribute__((section(".table.kVehsubPaint"), used)) = {
    {.type = 6, .label = "Colour"},
    {.type = 3, .label = "Colour", .value = &g_vehsubColour, .min = 0, .max = 140, .step = 1}, /* werkt: v0.6 slider 0xc3d80; index -> gradient FUN_0016cd63 -> open nearest-colour path */
    {.type = 4, .label = "Finish", .value = &g_vehsubFinish, .min = 0, .max = 6, .names = kVehsubFinish}, /* werkt: v0.6 .text 0x1545d..0x15607, token table 0xfaf20 per finish */
    {.type = 6, .label = "Rainbow"},
    {.type = 2, .label = "Rainbow paint", .value = &g_vehsubRainbow}, /* werkt: v0.6 toggle 0xc3e40, cycle at .text 0x13dfb (hue list there, gradient here) */
    {.type = 3, .label = "Rainbow speed", .value = &g_vehsubRainbowSpeed, .min = 1, .max = 10, .step = 1}, /* werkt: v0.6 .text 0x13e24: step every 72 - 6 * speed frames */
    {.type = 6, .label = "Game shop paints"},
    {.type = 1, .page = 41, .arg = 114, .label = "Paint types (pearl, flake)"}, /* link: p41 arg 114; effect: needs a console run; read-only category 0x1b060a0c via vc_collect, no replace */
    {.type = 1, .page = 41, .arg = 115, .label = "Respray colours (by name)"}, /* link: p41 arg 115; effect: needs a console run; read-only category 0x45080836 via vc_collect, no replace */
    {.type = 1, .page = 41, .arg = 84, .label = "Wraps & liveries (gold)"}, /* link: p41 arg 84; effect: needs a console run; read-only category 0x805d8f10 via vc_collect, no replace */
    {.type = 1, .page = 41, .arg = 116, .label = "Body trim (gold, carbon)"}, /* link: p41 arg 116; effect: needs a console run; read-only category 0xd2d6addc via vc_collect, no replace */
};

/* v0.6 p81: Extras. */
const MenuItem kVehsubExtras[27] __attribute__((section(".table.kVehsubExtras"), used)) = {
    {.type = 6, .label = "Car"},
    {.type = 2, .label = "Freeze vehicle", .value = &g_vehsubFreeze}, /* werkt: FUN_0019c7ce case 1 (.text 0x9c7fa) */
    {.type = 2, .label = "Car on fire", .value = &g_vehsubFire}, /* deels: FUN_0019c7ce case 3 (.text 0x9c840), only the on branch; see REPORT.md */
    {.type = 2, .label = "Keep engine on", .value = &g_vehsubEngineOn}, /* werkt: FUN_0019c7ce case 4 (.text 0x9c8f5) */
    {.type = 2, .label = "Drift mode (low tyre grip)", .value = &g_vehsubDrift}, /* deels (fun_vehicle): save/set/restore machine (.text 0x41b56): grip 60/40, originals 0x184444/48, dirty 0x184440; game-side handling writer is a gap in v0.6 itself; test_fun_vehicle */
    {.type = 6, .label = "Driving"},
    {.type = 2, .label = "Instant stop (L2+X)", .value = &g_vehsubInstantStop}, /* werkt: vehsub_parts: .text 0x420d8..0x42124, L2+X edge -> 0x71a6830 (veh, 0, 0) */
    {.type = 4, .label = "Car weapons (hold R3)", .value = &g_vehsubCarWeapons, .min = 0, .max = 5, .names = kVehsubCarWeapons}, /* deels (fun_vehicle): R3 bit 0x4 latch (0x18440c) + cadence .text 0x422a4 (20/30 ticks, x2 in car, latch 5/10); the shot native stays open in the v0.6 path; test_fun_vehicle */
    {.type = 2, .label = "Hydraulics (L1 + stick)", .value = &g_vehsubHydraulics}, /* deels (fun_vehicle): FUN_0019b4ad @ .text 0x423bf, L1 bit 0x400 edge, stick bytes via seam (port has no axis plumbing); hop 4.0, stick scale 3.0/-3.0 over 127; test_fun_vehicle */
    {.type = 2, .label = "Collision bomb", .value = &g_vehsubCollisionBomb}, /* deels (fun_vehicle): .text 0x43a0f/0x43c0c: decel gate (12/8), 8 slots, 0x6f5df30 query + 0x6f5ea90 field 0xff + 0x6f55d00 blast, restore after 90/45 ticks; scan via fx nearby (v0.6 enumerator is menu-internal); test_fun_vehicle */
    {.type = 4, .action = 58, .arg = 513, .label = "Trick (in a car, X runs it)", .value = &g_vehsubTrick, .min = 0, .max = 6, .names = kVehsubTrick}, /* deels (fun_vehicle): action byte 1 (.text 0x3ee63), impulse table 0x101ee0 via FUN_0019b4ad @ 0x3ee9c + angular follow-up 0x44bc8 (countdown 46/23 under 40/20); test_fun_vehicle */
    {.type = 4, .label = "Speed limiter (my car)", .value = &g_vehsubSpeedLimiter, .min = 0, .max = 5, .names = kVehsubSpeedLimiter}, /* werkt: .text 0x4213b..0x42256 */
    {.type = 2, .label = "Auto-drive to waypoint (driver)", .value = &g_vehsubAutoDrive}, /* deels (fun_vehicle): driver seat 0x6eecd00 @ 0x4288d, drive task 0x71293e0 @ 0x42912 (7 slots); waypoint via seam (v0.6 map copy 0x184470 has no port readout), arrival 3 m / 360 ticks; test_fun_vehicle */
    {.type = 4, .label = "R1 stunt (hold R1)", .value = &g_vehsubStunt, .min = 0, .max = 4, .names = kVehsubStunt}, /* deels (fun_vehicle): R1 bit 0x800, FUN_0019ca05 @ .text 0x4256f (read 0x6f6bd50 + angular), base angles 0.45/-0.35/-0.45, live-trim +0x48/+0x58, scale 8/-8, clamp ±4; test_fun_vehicle */
    {.type = 2, .label = "Spin", .value = &g_vehsubSpin}, /* deels (fun_vehicle): FUN_0019ca05 @ .text 0x425aa (edx=0, 5.0 around the up column 0x60); test_fun_vehicle */
    {.type = 6, .label = "Lights and siren"},
    {.type = 4, .label = "Indicators", .value = &g_vehsubIndicators, .min = 0, .max = 3, .names = kVehsubIndicators}, /* werkt: FUN_0019c7ce case 0xb (.text 0x9c879) */
    {.type = 2, .label = "Siren", .value = &g_vehsubSiren}, /* werkt: FUN_0019c7ce case 7 (.text 0x9c98c) */
    {.type = 2, .label = "Mute siren", .value = &g_vehsubMuteSiren}, /* werkt: FUN_0019c7ce case 8 (.text 0x9c82a) */
    {.type = 4, .label = "See-through", .value = &g_vehsubSeeThrough, .min = 0, .max = 4, .names = kVehsubSeeThrough}, /* werkt: FUN_0019c7ce case 6 (.text 0x9c952) */
    {.type = 6, .label = "Seats"},
    {.type = 0, .action = 58, .arg = 514, .label = "Next seat"}, /* werkt: v0.6 0x13e60e.c VMA 0x3f737, 0x15ee68.c and 0x15ea2c.c; test_vehsub_parts.c */
    {.type = 0, .action = 58, .arg = 516, .label = "Shuffle seat (animated)"}, /* werkt: v0.6 0x13e60e.c VMA 0x4537e, case 4; mission class refused; test_vehsub_parts.c */
    {.type = 6, .label = "Last car"},
    {.type = 4, .label = "Carry nearest car", .value = &g_vehsubCarry, .min = 0, .max = 3, .names = kVehsubCarry}, /* deels (fun_vehicle): detach 0x6f5b310 @ 0x4297d, attach 0x6f63bb0 @ 0x44c29 (14 slots, mode offsets from obj +0x44/+0x48); pick via fx nearby 20 m (0xd3704); test_fun_vehicle */
    {.type = 0, .action = 58, .arg = 534, .label = "Last car: come to me"}, /* deels (fun_vehicle): driver check GAME_VEHICLE_SEATS @ .text 0x4575a (+0x84 occupancy), mission-class gate 0x9b609, flag 0x703ee80 + task 0x71425b0 @ 0x453fd; free-seat branch 0x45823 and the 0x32c0430/0x2107e80 callbacks stay open; test_fun_vehicle */
    {.type = 0, .action = 58, .arg = 533, .label = "Clone last car (model)"}, /* werkt: .text 0x4545f..0x45548 through the open spawn request */
};

/* v0.6 p90: Spawn Options Menu. The three rows the open Vehicle Menu (page 37) already has are the same settings:
 * they point at the same globals (g_vsInside, g_vsReplace) and the same action id (26, pad.c run_action). */
const MenuItem kVehsubSpawnOptions[6] __attribute__((section(".table.kVehsubSpawnOptions"), used)) = {
    {.type = 2, .label = "Spawn inside", .value = &g_vsInside}, /* werkt: same global as page 37 row 1 (veh_spawn_tick) */
    {.type = 2, .label = "Aircraft spawn in the air", .value = &g_vehsubAircraftAir}, /* effect: needs a console run; vehsub_spawn_height: indexed aircraft with spawn-inside only (0x6a90) */
    {.type = 2, .label = "Delete previous spawn", .value = &g_vsReplace}, /* werkt: same global as page 37 row 2 (veh_retire_last) */
    {.type = 2, .label = "Random style", .value = &g_vehsubRandomStyle}, /* effect: needs the .text 0x16ec6 style timer target and eligible token pool for the new car only */
    {.type = 2, .label = "Spawn customized", .value = &g_vehsubSpawnCustom}, /* effect: needs the .text 0x16ee6 timer consumer, category order and exclusion of XML restores. */
    {.type = 0, .action = 26, .arg = 0, .label = "Delete last spawned"}, /* werkt: same action as page 37 row 3 (pad.c case 26 -> g_vsDelete) */
};

/* v0.6 p110: Stance & wheels. The eighteen sliders are one array in v0.6 (0x184f30..0x184f74). */
const MenuItem kVehsubStance[25] __attribute__((section(".table.kVehsubStance"), used)) = {
    {.type = 6, .label = "Suspension"},
    {.type = 3, .label = "Ride height", .value = &g_vehsubRideHeight, .min = -30, .max = 30, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Ride height front", .value = &g_vehsubRideHeightFront, .min = -30, .max = 30, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Ride height rear", .value = &g_vehsubRideHeightRear, .min = -30, .max = 30, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Camber", .value = &g_vehsubCamber, .min = -10, .max = 10, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Camber front", .value = &g_vehsubCamberFront, .min = -10, .max = 10, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Camber rear", .value = &g_vehsubCamberRear, .min = -10, .max = 10, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 6, .label = "Wheels"},
    {.type = 3, .label = "Track width", .value = &g_vehsubTrackWidth, .min = -8, .max = 30, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Track width front", .value = &g_vehsubTrackWidthFront, .min = -8, .max = 30, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Track width rear", .value = &g_vehsubTrackWidthRear, .min = -8, .max = 30, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Rim size", .value = &g_vehsubRimSize, .min = -15, .max = 20, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Rim size front", .value = &g_vehsubRimSizeFront, .min = -15, .max = 20, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Rim size rear", .value = &g_vehsubRimSizeRear, .min = -15, .max = 20, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Wheel size", .value = &g_vehsubWheelSize, .min = -8, .max = 15, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Wheel size front", .value = &g_vehsubWheelSizeFront, .min = -8, .max = 15, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Wheel size rear", .value = &g_vehsubWheelSizeRear, .min = -8, .max = 15, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Wheel width", .value = &g_vehsubWheelWidth, .min = -6, .max = 10, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Wheel width front", .value = &g_vehsubWheelWidthFront, .min = -6, .max = 10, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 3, .label = "Wheel width rear", .value = &g_vehsubWheelWidthRear, .min = -6, .max = 10, .step = 1}, /* werkt: vehsub_parts: FUN_001a7e48 + FUN_001a7fd3, .text 0x35d5d..0x35faa */
    {.type = 1, .page = 40, .arg = 0, .label = "Wheel design (Customize)"}, /* werkt: the open Customize page (page 40) is the v0.6 p40 target */
    {.type = 6, .label = "Lights"},
    {.type = 4, .label = "Tail light tint (?)", .value = &g_vehsubTailTint, .min = 0, .max = 13, .names = kVehsubLightTint}, /* werkt: vehsub_parts: FUN_001a7e48 index 19, .text 0x35faa */
    {.type = 4, .label = "Headlight tint (?)", .value = &g_vehsubHeadTint, .min = 0, .max = 13, .names = kVehsubLightTint}, /* werkt: vehsub_parts: FUN_001a7e48 index 18, .text 0x35faa */
    {.type = 0, .action = 30, .arg = 1, .label = "Reset to stock"}, /* werkt: FUN_001ab7a9 case 0x1d sets zero; vehsub_parts restores the prior items at .text 0x35f5c..0x35faa */
};

/* v0.6 p177: Funny car. The Height slider shows two decimals in v0.6 (record flags = 2): 50 is 0.50 m. */
const MenuItem kVehsubFunny[3] __attribute__((section(".table.kVehsubFunny"), used)) = {
    {.type = 4, .label = "Disguise", .value = &g_vehsubDisguise, .min = 0, .max = 11, .names = kVehsubDisguise}, /* effect: needs a console run; nearby_more_funny_tick: the choice picks the prop hash of the transcribed 0xfb260 table through the index map 0x1024bc (nearby_more.c kFunnyIndex/kFunnyHash), only while Disguise my car is on; test_nearby_more */
    {.type = 3, .flags = 2, .label = "Height (m)", .value = &g_vehsubHeight, .min = -100, .max = 300, .step = 10}, /* effect: needs a console run; nearby_more_funny_tick: cm / 100 into the 14-slot attach (0x9ed94..0x9edea) and the reattach of the owned prop when the slider changes (0x43f01..0x43f39, nm_funny_height); test_nearby_more */
    {.type = 2, .label = "Disguise my car", .value = &g_vehsubDisguiseOn}, /* effect: needs a console run; nearby_more_funny_tick runs the v0.6 machine 0x43dc2..0x44f8a (nm_funny_tick): hide a visible car (0x43e21/0x440fc), spawn the prop through the Spooner creator (v0.6 queue FUN_001649b1 not ported), attach at the height, reattach on car change or slider, detach and show the car on off (0x9af15); on release the prop stays a Spooner object; test_nearby_more */
};

/* Page registry, in menu order. Counts are the v0.6 row counts. */
const VehsubPageRow kVehsubPages[5] __attribute__((section(".table.kVehsubPages"), used)) = {
    {OL_VEHSUB_PAINT_PAGE, 11, "Paint", kVehsubPaint},
    {OL_VEHSUB_EXTRAS_PAGE, 27, "Extras", kVehsubExtras},
    {OL_VEHSUB_SPAWN_OPTIONS_PAGE, 6, "Spawn Options Menu", kVehsubSpawnOptions},
    {OL_VEHSUB_STANCE_PAGE, 25, "Stance & wheels", kVehsubStance},
    {OL_VEHSUB_FUNNY_PAGE, 3, "Funny car", kVehsubFunny},
};
