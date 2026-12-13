/* Bodyguard Menu: the v0.6 rows of pages 63/66/85/159/181/237/238, one table per page, hand written in the same
 * MenuItem layout as the generated tables. Row order, type, action, arg and label are the v0.6 dump
 * (/path/to/home/.hermes/cache/scratch/v06-areas/bodyguard.json) verbatim; the page id in .page is this port's id.
 *
 * Type-1 rows whose v0.6 target page is outside the dump become type-5 placeholders that name the missing page
 * (they are visible but not selectable), so no row silently opens the wrong menu.
 * Action rows carry the v0.6 action/arg pair. The preceding comment marks the effect's evidence or the
 * remaining gap. Toggles and sliders write g_bodyguard (bodyguard_menu.h).
 * Type-4 option lists and slider min/max/step are the ones of the v0.6 menu image: each row record there is this
 * MenuItem plus a hash, and tools/v06_row_metadata.py reads it (output: parity/v06/row-metadata.json, pages 66, 63,
 * 85, 159, 181, 237, 238). Every list is static in v0.6; none is filled at run time. */
#include "tables.h"
#include "../bodyguard_model_picker.h"
#include "bodyguard_menu.h"

/* Choice lists of the v0.6 type-4 rows, in v0.6 order; the address is the names array in the v0.6 image. Each ends
 * in a 0 slot, so max = count - 1. kGuardWeapon is one array in v0.6 too: both Weapon rows point at it. */
/* v0.6 0xc68b0, 7 options: p66 row 15, p181 row 2 */
static const char* const kGuardWeapon[] = {
    "None", "Girardi ES9", "AdB PD-90", "Fortune & Son Moreland 850", "Duke 556", "Kozlov KZ-59", "AdB M350",
    0,
};
/* v0.6 0xc68f0, 6 options: p66 row 17 */
static const char* const kGuardFormation[] = {
    "Loose", "Line behind", "Single file", "V / wedge", "Circle around me", "Side by side",
    0,
};
/* v0.6 0xc5d50, 7 options: p63 row 0 */
static const char* const kAnimPlayOn[] = {
    "Me", "Nearest ped", "All nearby peds on foot", "My bodyguards", "My clones", "Spooner ped (selected)",
    "All Spooner peds",
    0,
};
/* v0.6 0xc5d90, 3 options: p63 row 5 */
static const char* const kAnimBlend[] = {"Off", "Smooth", "Very smooth", 0};
/* v0.6 0xc5db0, 17 options: p63 row 8 */
static const char* const kAnimWalkStyle[] = {
    "Off", "Angry", "Agitated", "Furious", "Cautious", "Excited", "Nervous", "Relaxed", "Anxious", "Scared",
    "Panic", "Curious", "Brave", "Combat", "WTF", "Shocked (Lucia)", "Sexy (Lucia)",
    0,
};
/* v0.6 0xc5e40, 5 options: p63 row 9 */
static const char* const kAnimSyncPartner[] = {
    "Off", "Me", "Nearest ped", "A bodyguard", "Spooner ped (selected)",
    0,
};
/* v0.6 0xc9020, 5 options: p85 row 0 */
static const char* const kFaceDict[] = {
    "Lucia mood (26)", "Jason mood (29)", "Lucia layer (35)", "Lucia 1-shot (13)", "Jason 1-shot (12)",
    0,
};
/* v0.6 0xc9050, 11 options: p85 row 4 */
static const char* const kScenario[] = {
    "Smoke", "Arms crossed", "Wait", "Phone", "Stand", "Sit ground", "Sit + phone", "Lean + phone", "Lean wall",
    "Sit ground 2", "Lean wall 2",
    0,
};
/* v0.6 0xccaf0, 3 options: p181 row 0 */
static const char* const kAttackerModel[] = {"Cartel", "Armored SWAT", "Security", 0};
/* v0.6 0xccb10, 2 options: p181 row 4 */
static const char* const kVehicleAttackers[] = {"Car", "Heli (?)", 0};
/* v0.6 0xccb20, 3 options: p181 row 5 */
static const char* const kCloneAs[] = {"Neutral", "Companion", "Enemy", 0};
/* v0.6 0xd05f0, 3 options: p237 row 2 */
static const char* const kPet[] = {"German shepherd", "Doberman", "Border collie", 0};
/* v0.6 0xd0610, 3 options: p237 row 3 */
static const char* const kChauffeur[] = {"Safe", "Fast", "Reckless", 0};
/* v0.6 0xd07f0, 4 options: p238 row 0 */
static const char* const kWalkMe[] = {"Off", "Walk", "Run", "Wander", 0};

/* Bodyguard Menu (v0.6 p66) */
const MenuItem kBodyguard[30] __attribute__((section(".table.kBodyguard"), used)) = {
    /* effect: bodyguard_effects.c; 0x16a6a8.c -> 0x169fb9.c, ELF 0xfb9b0 and 0x2fe76..0x2feb5; test_spawn_weapon */
    {.type = 0, .action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_SPAWN, .label = "Spawn bodyguard(s)"},
    /* effect: bodyguard_effects.c; v0.6 FUN_0016a2e7 -> FUN_0015e85c, roster only */
    {.type = 0, .action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_DELETE, .label = "Delete all bodyguards"},
    /* effect: bodyguard_effects.c; v0.6 FUN_0012c0fe VMA 0x2e078..0x2e106, invincibility off then health zero */
    {.type = 0, .action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_KILL, .label = "Kill all bodyguards"},
    /* effect: bodyguard_extra.c; v0.6 VMA 0x1cd76 -> FUN_0016ba65, stop the tracked animation set */
    {.type = 0, .action = BODYGUARD_ACTION_ANIM, .arg = BODYGUARD_ANIM_STOP, .label = "Stop animation"},
    /* effect: bodyguard_effects.c; 0x12c0fe.c LAB_0012df41 -> 0x169fb9.c, ELF 0x2fe76..0x2feb5; test_give_weapon */
    {.type = 0, .action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_GIVE_WEAPON, .label = "Give weapon to guards"},
    /* effect: bodyguard_effects.c; v0.6 0x12c0fe.c VMA 0x2d137..0x2d277, test_revive; port lacks human/mission filters */
    {.type = 0, .action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_REVIVE, .label = "Revive dead ped next to me"},
    {.type = 2, .label = "Invincible", .value = &g_bodyguard.invincible},
    {.type = 2, .label = "Follow me", .value = &g_bodyguard.follow},
    {.type = 2, .label = "Attack my target", .value = &g_bodyguard.attack_target},
    {.type = 2, .label = "Hold fire until I shoot", .value = &g_bodyguard.hold_fire},
    {.type = 3, .label = "Max chase distance (m)", .value = &g_bodyguard.max_chase, .min = 0, .max = 150, .step = 10},
    {.type = 6, .label = "Guards"},
    /* v0.6 p17 (Model Changer list): 17 categorieen uit kModelCats, daarna de modellen van die
     * categorie uit kModels. bodyguard_model_picker.c zet g_bodyguardModel via de bestaande
     * actiewachtrij (BODYGUARD_ACTION_EXTRA met arg boven BMP_ARG_BASE). */
    {.type = 1, .page = BMP_CATS_PAGE, .arg = 0, .label = "Pick model (Model Changer list)"},
    /* effect: bodyguard_extra.c; v0.6 FUN_0012c0fe arg 0xc -> FUN_0016adcf; selects the next spawn model */
    {.type = 0, .action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_TYPE_MODEL, .label = "Type model name"},
    {.type = 3, .label = "Count", .value = &g_bodyguard.count, .min = 1, .max = 8, .step = 1},
    {.type = 4, .label = "Weapon", .value = &g_bodyguard.weapon, .min = 0, .max = 6, .names = kGuardWeapon},
    /* effect: needs a console run; v0.6 .text 0x1d42d..0x1d5d4 + 0x2df34, test_bodyguard_more; needs a bound guard list (bodyguard_more_bind_guards) (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_ANIM, .arg = BODYGUARD_ANIM_TYPE_WEAPON, .label = "Type weapon name for guards"},
    {.type = 4, .label = "Formation", .value = &g_bodyguard.formation, .min = 0, .max = 5, .names = kGuardFormation},
    {.type = 3, .label = "Spacing (m)", .value = &g_bodyguard.spacing, .min = 1, .max = 8, .step = 1},
    {.type = 6, .label = "Menus"},
    {.type = 1, .page = BODYGUARD_ANIMATIONS_PAGE, .arg = 3, .label = "Animations (play on bodyguards)"},
    /* page: v0.6 p22 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 2, .label = "Outfit Changer (dress guards)", .text = "v0.6 p22 not ported"},
    {.type = 3, .label = "Guard to dress (0 = all)", .value = &g_bodyguard.guard_to_dress, .min = 0, .max = 8, .step = 1},
    /* page: v0.6 p99 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 2, .label = "Consumables (guards use them)", .text = "v0.6 p99 not ported"},
    {.type = 3, .label = "Guard to use them (0 = all)", .value = &g_bodyguard.guard_to_use, .min = 0, .max = 8, .step = 1},
    /* page: v0.6 p250 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 0, .label = "Outfits per bodyguard", .text = "v0.6 p250 not ported"},
    {.type = 1, .page = BODYGUARD_CONVOY_PAGE, .arg = 0, .label = "Vehicle convoy"},
    /* page: v0.6 p100 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 2, .label = "Weapon Editor (guards' guns)", .text = "v0.6 p100 not ported"},
    {.type = 1, .page = BODYGUARD_OTHER_PEDS_PAGE, .arg = 0, .label = "Other peds"},
    {.type = 1, .page = BODYGUARD_PLAYER_ACTIONS_PAGE, .arg = 0, .label = "Player actions"},
};

/* Animations (play on bodyguards) (v0.6 p63) */
const MenuItem kBodyguardAnimations[33] __attribute__((section(".table.kBodyguardAnimations"), used)) = {
    {.type = 4, .label = "Play on", .value = &g_bodyguard.play_on, .min = 0, .max = 6, .names = kAnimPlayOn},
    {.type = 3, .label = "Radius (m)", .value = &g_bodyguard.radius, .min = 5, .max = 100, .step = 5},
    /* effect: needs a console run; OSK prompt 3 + 0x1d644/0x21970, only Play on = Me with Sync = Off; needs FUN_00172f7e targets and the partner flow (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_ANIM, .arg = BODYGUARD_ANIM_TYPE, .label = "Type animation (dict clip)"},
    /* effect: needs a console run; OSK prompt 4, 0x703b2f0 4 slots (.text 0x1e349), only Play on = Me; needs FUN_00172f7e targets (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_ANIM, .arg = BODYGUARD_ANIM_TYPE_FACE, .label = "Type facial animation (dict clip)"},
    {.type = 2, .label = "Loop", .value = &g_bodyguard.loop},
    {.type = 4, .label = "Blend (smooth loop)", .value = &g_bodyguard.blend, .min = 0, .max = 2, .names = kAnimBlend},
    /* effect: bodyguard_extra.c; v0.6 VMA 0x1cd76 -> FUN_0016ba65, stop the tracked animation set */
    {.type = 0, .action = BODYGUARD_ACTION_ANIM, .arg = BODYGUARD_ANIM_STOP, .label = "Stop animation"},
    /* page: v0.6 p161 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 0, .label = "Playing now", .text = "v0.6 p161 not ported"},
    {.type = 4, .label = "Walk style (mood)", .value = &g_bodyguard.walk_style, .min = 0, .max = 16, .names = kAnimWalkStyle},
    {.type = 4, .label = "Sync with partner (?)", .value = &g_bodyguard.sync_partner, .min = 0, .max = 4, .names = kAnimSyncPartner},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1048581, .label = "Paired (ready)", .text = "v0.6 p70 not ported"},
    {.type = 1, .page = BODYGUARD_FACE_PAGE, .arg = 0, .label = "Face, scenarios, voice"},
    {.type = 6, .label = "Quick"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1048576, .label = "Dances", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1048577, .label = "Strip club", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1048578, .label = "Sexy", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1048579, .label = "Gestures", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1048580, .label = "Fun", .text = "v0.6 p70 not ported"},
    {.type = 6, .label = "All animations"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 0, .label = "Facial (182)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 1, .label = "Dances (1362)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 2, .label = "Workout (288)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 3, .label = "Phone &amp; selfies (2018)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 4, .label = "Smoking &amp; drinking (4393)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 5, .label = "Gestures &amp; reactions (7972)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 6, .label = "Animals (4276)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 7, .label = "Vehicles (12065)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 8, .label = "Combat (9311)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 9, .label = "Sitting &amp; lying (5127)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 10, .label = "Movement (6925)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 11, .label = "Ambient &amp; scenarios (3319)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 12, .label = "Cutscenes &amp; missions (7220)", .text = "v0.6 p70 not ported"},
    /* page: v0.6 p70 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 13, .label = "Other (5661)", .text = "v0.6 p70 not ported"},
};

/* Face, scenarios, voice (v0.6 p85) */
const MenuItem kBodyguardFace[9] __attribute__((section(".table.kBodyguardFace"), used)) = {
    {.type = 4, .label = "Face dict", .value = &g_bodyguard.face_dict, .min = 0, .max = 4, .names = kFaceDict},
    {.type = 3, .label = "Face clip #", .value = &g_bodyguard.face_clip, .min = 1, .max = 35, .step = 1},
    /* effect: bodyguard_extra.c; FUN_001959e2 arg 2 and v0.6 VMA 0x1e322..0x1e34e; player only */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_FACE_PLAY, .label = "Play face clip"},
    /* effect: bodyguard_extra.c; FUN_001959e2 arg 7 -> FUN_0016ba65, release facial dict and reset */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_FACE_STOP, .label = "Stop face clip"},
    /* effect: bodyguard_extra.c; FUN_001959e2 VMA 0x95cf1, player only */
    {.type = 4, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_FACE_SCENARIO, .label = "Scenario", .value = &g_bodyguard.scenario, .min = 0, .max = 10, .names = kScenario},
    /* effect: bodyguard_extra.c; FUN_001959e2 VMA 0x95d4d, stop the requested player scenario */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_FACE_SCENARIO_STOP, .label = "Stop scenario"},
    {.type = 6, .label = "Voice"},
    {.type = 3, .label = "Pain sound type", .value = &g_bodyguard.pain_sound, .min = 0, .max = 13, .step = 1},
    /* effect: bodyguard_extra.c; FUN_001959e2 VMA 0x95eea, player only */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_FACE_OUCH, .label = "Say ouch"},
};

/* Vehicle convoy (v0.6 p159) */
const MenuItem kBodyguardConvoy[7] __attribute__((section(".table.kBodyguardConvoy"), used)) = {
    {.type = 2, .label = "Convoy (guards drive behind me)", .value = &g_bodyguard.convoy},
    /* Status row: bodyguard_menu_item() fills in the convoy request state. */
    {.type = 5, .label = "Convoy", .text = ""},
    {.type = 6, .label = "Convoy cars (up to 3)"},
    /* effect: needs a console run; v0.6 .text 0xf339..0xf6bd, FUN_0016b7b8; test_bodyguard_more (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_CONVOY, .arg = BODYGUARD_CONVOY_ADD_NEAREST, .label = "Add nearest empty car"},
    /* effect: needs a console run; v0.6 .text 0xf2bd..0xf32d (0x719f040), FUN_0016b7b8; test_bodyguard_more (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_CONVOY, .arg = BODYGUARD_CONVOY_ADD_MINE, .label = "Add my car (I take another)"},
    /* page: v0.6 p38 is not in this area's dump; visible, not selectable */
    {.type = 5, .arg = 0, .label = "Spawn convoy car (vehicle list)", .text = "v0.6 p38 not ported"},
    /* effect: needs a console run; v0.6 .text 0xf287..0xf37c and upkeep 0x1055d..0x10626; needs the r13b gate and the forced-delete branch (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_CONVOY, .arg = BODYGUARD_CONVOY_REMOVE, .label = "Remove convoy cars"},
};

/* Spawn and attackers (v0.6 p181) */
const MenuItem kBodyguardAttackers[10] __attribute__((section(".table.kBodyguardAttackers"), used)) = {
    {.type = 4, .label = "Model", .value = &g_bodyguard.attacker_model, .min = 0, .max = 2, .names = kAttackerModel},
    {.type = 3, .label = "Count", .value = &g_bodyguard.attacker_count, .min = 1, .max = 6, .step = 1},
    {.type = 4, .label = "Weapon", .value = &g_bodyguard.attacker_weapon, .min = 0, .max = 6, .names = kGuardWeapon},
    /* effect: needs 0x13e60e.c group 8 case 1 to carry the attacker weapon selection through ped creation and the subsequent equipment job */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_SPAWN_ATTACKERS, .label = "Spawn attackers"},
    /* effect: needs the group-8 vehicle/driver pairing, Car/Heli model data and hostile task dispatch */
    {.type = 4, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_VEHICLE_ATTACKERS, .label = "Vehicle attackers", .value = &g_bodyguard.vehicle_attackers, .min = 0, .max = 1, .names = kVehicleAttackers},
    /* effect: needs clone model/appearance transfer and the Neutral/Companion/Enemy relationship mapping from group 8 */
    {.type = 4, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_CLONE, .label = "Clone of me as", .value = &g_bodyguard.clone_as, .min = 0, .max = 2, .names = kCloneAs},
    /* effect: needs group-8 seat enumeration and exact spawned-ped ownership, no overwrite of occupied seats */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_PASSENGERS, .label = "Passengers in my car"},
    /* effect: needs group-8 stationary task and lifetime; guard follow setup is not a sentry task */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_SENTRY, .label = "Sentry here"},
    /* effect: bodyguard_effects.c; v0.6 FUN_0013e60e group 8 case 0x1f, dog model and hostile setup */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_ATTACK_DOGS, .label = "Attack dogs (?)"},
    /* effect: bodyguard_effects.c; v0.6 FUN_0013e60e group 8 case 2, sweep implemented attacker kind */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_DELETE_ATTACKERS, .label = "Delete attackers"},
};

/* Other peds (v0.6 p237) */
const MenuItem kBodyguardOtherPeds[7] __attribute__((section(".table.kBodyguardOtherPeds"), used)) = {
    {.type = 1, .page = BODYGUARD_ATTACKERS_PAGE, .arg = 0, .label = "Spawn and attackers"},
    {.type = 6, .label = "Pet & chauffeur"},
    /* effect: needs a console run; v0.6 group 8 case 0xd, creation kind 3 .text 0x44cb8..0x44ec0 (0x713c070, 14 slots); test_bodyguard_more (built in bodyguard_more.c) */
    {.type = 4, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_PET, .label = "Pet", .value = &g_bodyguard.pet, .min = 0, .max = 2, .names = kPet},
    /* effect: needs vehicle creation FUN_0019bc68/FUN_0015d11c, waypoint FUN_0015cca6 and ground z FUN_0019b396; the drive task FUN_0019bec5 is in bodyguard_more.c (bm_chauffeur_task) */
    {.type = 4, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_CHAUFFEUR, .label = "Chauffeur to waypoint", .value = &g_bodyguard.chauffeur, .min = 0, .max = 2, .names = kChauffeur},
    /* effect: needs a console run; v0.6 group 8 case 0xf; vacuous until a chauffeur producer exists (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_DISMISS_CHAUFFEUR, .label = "Dismiss chauffeur"},
    {.type = 6, .label = "Clean up"},
    /* effect: bodyguard_effects.c; v0.6 FUN_0013e60e group 8 case 9, sweep implemented extra-ped roster */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_DELETE_SPAWNED, .label = "Delete spawned peds"},
};

/* Player actions (v0.6 p238) */
const MenuItem kBodyguardPlayerActions[4] __attribute__((section(".table.kBodyguardPlayerActions"), used)) = {
    {.type = 4, .label = "Walk me to waypoint", .value = &g_bodyguard.walk_me, .min = 0, .max = 3, .names = kWalkMe},
    /* effect: needs a console run; v0.6 group 8 case 0x11 (CHANGE_PLAYER_PED 0x707c7a0, 6 slots); test_bodyguard_more (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_BECOME_ANIMAL, .label = "Become nearest animal"},
    /* effect: bodyguard_extra.c; v0.6 0x13e60e.c VMA 0x3e60e group 8 case 0x12 -> 0x16a328.c VMA 0x6a328, arg 2; test_bodyguard_extra.py and test_playermodel_return.py */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_RETURN_BODY, .label = "Return to my body"},
    /* effect: needs a console run; the swing with a racket held is built (dict 0xa9e09b7a, 0x713e140); needs the racket grant FUN_00160e3a (game 0x1edc2b0, 9 arguments) (built in bodyguard_more.c) */
    {.type = 0, .action = BODYGUARD_ACTION_EXTRA, .arg = BODYGUARD_PED_TENNIS, .label = "Tennis swing (+racket, saved)"},
};

