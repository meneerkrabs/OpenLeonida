/* Main > Self Menu, hand written from the v0.6 dump (parity/v06/rea/leonida06-menu-tree.txt
 * lines 1-79 and the per-row dump in scratch/v06-areas/self.json): same page order, same
 * row order, same types and the same action/argument pairs as Leonida v0.6.
 *
 * Types follow the shared MenuItem layout: 0 = command (action runs on X), 1 = subpage,
 * 2 = toggle on its own global, 3 = slider (min/max/step, own global), 4 = choice list
 * (names, own global; a non-zero action runs on X as well), 5 = read-only text, 6 = header.
 *
 * The choice lists and the slider min/max/step are the ones of the v0.6 menu image: each row
 * record there is this MenuItem plus a hash, and tools/v06_row_metadata.py reads it
 * (output: parity/v06/row-metadata.json, pages 49, 205, 206, 80, 207, 208, 111, 112). Every
 * list is static in v0.6 (.data.rel.ro); none is filled at run time. No game address is
 * invented anywhere in this file: rows whose effect needs game code say what they need.
 *
 * Page ids: see self_menu.h. OL_SELF_* 84..89 plus 111/112 (the two pages nested inside
 * Abilities keep their v0.6 numbers). */
#include "tables.h"
#include "self_menu.h"

/* Choice lists of the v0.6 type-4 rows, in v0.6 order; the address is the names array in the
 * v0.6 image. Each ends in a 0 slot, so max = count - 1 and names[max + 1] is the terminator. */
/* v0.6 0xcd780, 5 options: p205 row 15 */
static const char* const kSelfWetClothes[] = {"Off", "25", "50", "75", "100", 0};
/* v0.6 0xcdbf0, 4 options: p206 row 3 */
static const char* const kSelfRunSpeed[] = {"x2", "x3", "x4", "x5", 0};
/* v0.6 0xc7660, 4 options: p206 row 4 */
static const char* const kSelfSlowMotion[] = {"Off", "75%", "50%", "25%", 0};
/* v0.6 0xcdc10, 5 options: p206 row 7 */
static const char* const kSelfNoClipSpeed[] = {"Slow", "Normal", "Fast", "Very fast", "Max", 0};
/* v0.6 0xc7940, 4 options: p80 row 2 */
static const char* const kSelfFastSwim[] = {"Off", "x2", "x3", "x4", 0};
/* v0.6 0xc7960, 29 options: p80 row 10 */
static const char* const kSelfExplosion[] = {
    "Off", "Grenade", "Sticky bomb", "Molotov", "Big fire", "Hi-octane", "Car", "Plane", "Petrol pump", "Train",
    "Tanker", "Truck", "Helicopter", "Boat", "Rocket", "Torpedo", "Dynamite", "Dynamite stack", "Lightning",
    "Firework", "Gas canister", "Lantern", "Smoke", "Tear gas", "Steam", "Flame jet", "Water jet", "Extinguisher",
    "Bird crap",
    0,
};
/* v0.6 0xcdfc0, 4 options: p208 row 0 */
static const char* const kSelfForcefield[] = {"Off", "Push", "Destroy", "Push + Destroy", 0};
/* v0.6 0xcbfc0, 3 options: p111 row 1 */
static const char* const kSelfStance[] = {"Off", "Crouch", "Action mode", 0};
/* v0.6 0xcbfe0, 5 options: p111 row 4 */
static const char* const kSelfNoise[] = {"Off", "Silent", "25 %", "50 %", "75 %", 0};
/* v0.6 0xcc250, 3 options: p112 row 0 */
static const char* const kSelfWalkOn[] = {"Off", "Water", "Air (R1 up, L1 down)", 0};

/* v0.6 p49: God mode, Full heal, Refill armour, First person, Menus, then the five submenus. */
const MenuItem kSelf[10] __attribute__((section(".table.kSelf"), used)) = {
    {.type = 2, .label = "God mode", .value = &g_selfGod}, /* effect: connected; v0.6 0x167753.c @ 0x67753; test_god_mode_applies_and_undoes */
    {.type = 0, .action = 43, .arg = 1, .label = "Full heal"}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x9a78; test_full_heal; health only, raw recovery calls not ported */
    {.type = 0, .action = 43, .arg = 5, .label = "Refill armour"}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xabbd; test_refill_armour */
    {.type = 2, .label = "First person (on foot)", .value = &g_selfFirstPerson}, /* effect: needs a console run; ported in self_camera.c from v0.6 leonida06-menu.elf @ 0x12b91/0x12c2b, getter 0x6f1d160 and setter 0x6f189b0 still unconfirmed; test_self_camera */
    {.type = 6, .label = "Menus"},
    {.type = 1, .page = OL_SELF_HEALTH_PAGE, .label = "Health & body"},
    {.type = 1, .page = OL_SELF_MOVE_PAGE, .label = "Movement"},
    {.type = 1, .page = OL_SELF_ABILITIES_PAGE, .label = "Abilities"},
    {.type = 1, .page = OL_SELF_STEALTH_PAGE, .label = "Stealth & invisibility"},
    {.type = 1, .page = OL_SELF_POSSESS_PAGE, .label = "Possess, clone, forcefield"},
};

/* v0.6 p205: Health, Stamina and Body sections. */
const MenuItem kSelfHealth[17] __attribute__((section(".table.kSelfHealth"), used)) = {
    {.type = 6, .label = "Health"},
    {.type = 2, .label = "Infinite health (ragdoll)", .value = &g_selfInfHealth}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x988a; test_infinite_health */
    {.type = 2, .label = "No ragdoll", .value = &g_selfNoRagdoll}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x9820/0x9877; test_no_ragdoll */
    {.type = 2, .label = "Infinite breath", .value = &g_selfInfBreath}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xa9c0/0xaa45; test_infinite_breath */
    {.type = 3, .label = "Health (%)", .value = &g_selfHealth, .min = 5, .max = 100, .step = 5}, /* effect: connected; v0.6 0x13e60e.c @ 0x3f047; test_set_health_uses_the_percentage; input to Set health */
    {.type = 0, .action = 58, .arg = 264, .label = "Set health"}, /* effect: connected; v0.6 0x13e60e.c @ 0x3f8e9; test_set_health_uses_the_percentage */
    {.type = 0, .action = 50, .arg = 5, .label = "Suicide"}, /* effect: connected; v0.6 0x12c0fe.c @ 0x2ccb2; test_suicide_drops_god_mode_first */
    {.type = 6, .label = "Stamina"},
    {.type = 2, .label = "Infinite stamina", .value = &g_selfInfStamina}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x9b71; test_infinite_stamina */
    {.type = 2, .label = "Infinite focus", .value = &g_selfInfFocus}, /* effect: needs only a console run; fully transcribed from v0.6 leonida06-menu.elf @ 0x9fbe..0xa654 in self_focus.c (meter read 0x7087590 3 slots, write 0x7087cb0 4 slots, component glue 0xb0cc70/0x9c56f0); test_self_focus */
    {.type = 2, .label = "Focus on any model", .value = &g_selfFocusAny}, /* effect: needs the v0.6 menu-internal object lookup (menu 0x67a0e) and game-memory writes (component +0xb9 bits 1/2) on top of the proven apply natives 0x70826a0/0x70b7d150 (v0.6 leonida06-menu.elf @ 0x9b7b..0x9fb9, constants pinned in self_focus.c); test_self_focus */
    {.type = 6, .label = "Body"},
    {.type = 0, .action = 43, .arg = 2, .label = "Clean player"}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x9fe7; test_clean_player_and_clear_blood */
    {.type = 2, .label = "Lock sweat", .value = &g_selfLockSweat}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xa0b7; test_sweat_lock */
    {.type = 3, .label = "Sweat (%)", .value = &g_selfSweat, .min = 0, .max = 100, .step = 10}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xa28e; test_sweat_lock; requires Lock sweat */
    {.type = 4, .label = "Wet clothes up to (% of body)", .value = &g_selfWetClothes, .min = 0, .max = 4, .names = kSelfWetClothes}, /* effect: connected; v0.6 0x13e60e.c @ 0x40867; test_wet_clothes_and_auto_clean */
    {.type = 2, .label = "Auto-clean", .value = &g_selfAutoClean}, /* effect: connected; v0.6 0x13e60e.c @ 0x408af; test_wet_clothes_and_auto_clean */
};

/* v0.6 p206: movement, ending with the No clip section. */
const MenuItem kSelfMove[9] __attribute__((section(".table.kSelfMove"), used)) = {
    {.type = 2, .label = "Super jump", .value = &g_selfSuperJump}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xa760; test_super_jump */
    {.type = 3, .label = "Jump height", .value = &g_selfJumpHeight, .min = 1, .max = 10, .step = 1}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xa777; test_super_jump */
    {.type = 2, .label = "Super run", .value = &g_selfSuperRun}, /* effect: needs only a console run; fully transcribed from v0.6 leonida06-menu.elf @ 0xa2f0..0xa75b in self_move.c (gates 0x7120250/0x70374d0/0x70393b0, ray 0x70d06f0+0x70cf0a0, placement 0x6f69ae0); test_self_move */
    {.type = 4, .label = "Run speed", .value = &g_selfRunSpeed, .min = 0, .max = 3, .names = kSelfRunSpeed}, /* effect: needs only a console run; the v0.6 scale @ 0xa31f..0xa33f (keuze 0..3 -> x(v+1)) sits in the Super run placement of self_move.c; test_self_move */
    {.type = 4, .label = "Slow motion", .value = &g_selfSlowMotion, .min = 0, .max = 3, .names = kSelfSlowMotion}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xaccd; test_slow_motion */
    {.type = 6, .label = "No clip"},
    {.type = 2, .label = "No clip (L1/R1 down/up, L3 fast)", .value = &g_selfNoClip}, /* effect: connected; measured 2026-12-12 on PS5 with 0x6f753e0 and 0x6f76c60; test_self_noclip; 1,0 m stap zonder crash */
    {.type = 4, .label = "No clip speed", .value = &g_selfNoClipSpeed, .min = 0, .max = 4, .names = kSelfNoClipSpeed}, /* effect: connected; measured 2026-12-12 on PS5 3,11/9,89/79,19 m in 1,5 s; test_self_noclip */
    {.type = 2, .label = "Walk through walls", .value = &g_selfThroughWalls}, /* effect: connected; measured 2026-12-12 on PS5 0x6f76c60 toggle 0; test_self_noclip; blijft in massief blok staan */
};

/* v0.6 p80: abilities, the two nested pages, then the Powers section. */
const MenuItem kSelfAbilities[12] __attribute__((section(".table.kSelfAbilities"), used)) = {
    {.type = 2, .label = "Superman (R1 up, L1 down, L3 fast)", .value = &g_selfSuperman}, /* effect: needs only a console run; wired on the measured path of No clip (0x6f753e0 position, 0x6f76c60 collision, L1/R1 vertical, L3 fast); still to confirm: flight feel and undo on ped change */
    {.type = 2, .label = "Freeze position", .value = &g_selfFreeze}, /* effect: connected; v0.6 0x13e60e.c @ 0x3fea7; test_freeze_position; immediate release, not the original state wait */
    {.type = 4, .label = "Fast swim", .value = &g_selfFastSwim, .min = 0, .max = 3, .names = kSelfFastSwim}, /* effect: needs a console run; ported in self_swim.c from v0.6 0x13e60e.c @ 0x404ac/0x406b6 with ray 0x70d06f0+0x70cf0a0 and placement 0x6f69ae0; the placement still has to be shown to move a ped; test_self_swim */
    {.type = 0, .action = 58, .arg = 257, .label = "Ragdoll now"}, /* effect: connected; v0.6 0x13e60e.c @ 0x3e766/0x45879; test_ragdoll_now */
    {.type = 2, .label = "Seatbelt", .value = &g_selfSeatbelt}, /* effect: connected; v0.6 0x19c12f.c @ 0x9c12f; test_seatbelt_restores_the_flag_it_found */
    {.type = 2, .label = "Burn mode (fire-proof)", .value = &g_selfBurnMode}, /* effect: connected; v0.6 0x13e60e.c @ 0x3faf1/0x3fc2b; test_burn_mode; ignition at lines 1691..1709 and channel 8 via 0x19bff6.c @ 0x9bff6 */
    {.type = 1, .page = OL_SELF_FLIGHT_PAGE, .label = "Walk on water / air, flight"},
    {.type = 1, .page = OL_SELF_LOOK_PAGE, .label = "Body, look, sound"},
    {.type = 6, .label = "Powers"},
    {.type = 2, .label = "Ghost rider", .value = &g_selfGhostRider}, /* effect: needs a console run and the self_powers_tick() call in hooks.c; transcribed in self_powers.c from v0.6 0x199239.c @ 0x99366..0x993dc and 0x996a6..0x996fd (three Fire loops on the ped bones, engine fire flag with saved bit, wheel trail forced to Fire in particles_effects.c, ped-change and off cleanup); test_self_powers */
    {.type = 4, .action = 58, .arg = 1285, .label = "Explode myself (deadly)", .value = &g_selfExplode, .min = 0, .max = 28, .names = kSelfExplosion}, /* effect: connected; v0.6 0x1959e2.c @ 0x95e05; test_explode_myself */
    {.type = 2, .label = "Hulk: god, jump, punch", .value = &g_selfHulk}, /* effect: needs a console run, the self_powers_tick() call in hooks.c and the Super punch / Explosive punch melee rows (Weapon p223); v0.6 0x199239.c @ 0x99702..0x9979c only flips the five rows God mode, No ragdoll, Super jump, Super punch, Explosive punch and owns what it switched on (self_powers.c); the melee trigger and impulse live in those two rows, not in Hulk; test_self_powers */
};

/* v0.6 p207: ignoring, then the Invisible section. */
const MenuItem kSelfStealth[5] __attribute__((section(".table.kSelfStealth"), used)) = {
    {.type = 2, .label = "Everyone ignores you", .value = &g_selfIgnore}, /* effect: connected; v0.6 leonida06-menu.elf @ 0xaa56/0xab7f; test_everyone_ignores_you */
    {.type = 2, .label = "Undetectable (NPCs and police can't see you)", .value = &g_selfUndetectable}, /* effect: needs a console run and the wanted-reset consumer; ported in self_stealth.c from v0.6 0x12c0fe.c @ 0x2c301/0x2c627 (flag 57, ignore calls, NPC roster); test_self_stealth; old note: (0x12c0fe.c @ 0x2c301/0x2c627 (flag 57, wanted request, NPC register)) */
    {.type = 6, .label = "Invisible"},
    {.type = 2, .label = "Invisible", .value = &g_selfInvisible}, /* effect: connected; v0.6 0x12c0fe.c @ 0x2c2c2; test_invisible_alpha; alpha-only at 0% */
    {.type = 3, .label = "Invisible alpha (%)", .value = &g_selfInvisibleAlpha, .min = 0, .max = 100, .step = 10}, /* effect: connected; v0.6 0x12c0fe.c @ 0x2c2c2; test_invisible_alpha */
};

/* v0.6 p208: forcefield, then the Possess and Clone sections. */
const MenuItem kSelfPossess[9] __attribute__((section(".table.kSelfPossess"), used)) = {
    {.type = 4, .label = "Forcefield", .value = &g_selfForcefield, .min = 0, .max = 3, .names = kSelfForcefield}, /* effect: needs the target filters and separate Push/Destroy branches; the ragdoll exclusion is not the field (0x13e60e.c @ 0x3e766; self_effects.c act_ragdoll) */
    {.type = 6, .label = "Possess"},
    {.type = 3, .label = "Possess radius (m)", .value = &g_selfPossessRadius, .min = 10, .max = 500, .step = 10}, /* effect: needs a nearest-eligible-ped query applying the 10..500 m slider to a verified possession action */
    {.type = 0, .action = 50, .arg = 1, .label = "Possess nearest ped"}, /* effect: needs the action 50/1 consumer, candidate filters and ownership of the original character handle (self-weapon.md: action 50 dispatcher @ 0xabd47) */
    {.type = 0, .action = 50, .arg = 2, .label = "Return to my character"}, /* effect: needs the action 50/2 possession restore path, not the Player Model reset with the same pair (self-weapon.md: action 50 dispatcher @ 0xabd47; playermodel_effects.c page gate) */
    {.type = 2, .label = "Hold Square to possess", .value = &g_selfHoldSquare}, /* effect: needs the game-side Square hold threshold and gating tied to the verified possession target */
    {.type = 6, .label = "Clone"},
    {.type = 0, .action = 50, .arg = 3, .label = "Clone yourself"}, /* effect: needs the action 50/3 consumer, clone creation ABI and tracking of the returned clone; TSV CLONE_PED name alone is insufficient (self-weapon.md: action 50 @ 0xabd47; self_effects.c evidence rule) */
    {.type = 0, .action = 50, .arg = 4, .label = "Delete clones"}, /* effect: needs the action 50/4 consumer and cleanup limited to still-valid handles owned by the clone action (self-weapon.md: action 50 @ 0xabd47) */
};

/* v0.6 p111: body, look and sound. */
const MenuItem kSelfLook[9] __attribute__((section(".table.kSelfLook"), used)) = {
    {.type = 2, .label = "Flash invisibility", .value = &g_selfFlashInvis}, /* effect: connected; v0.6 0x13e60e.c @ 0x40910/0x40a2b; test_flash_invisibility; periodic, not triggered by hits */
    {.type = 4, .label = "Stance", .value = &g_selfStance, .min = 0, .max = 2, .names = kSelfStance}, /* effect: needs a console run and the self_stance_crouch() call in the self tick (self_effects.c); Crouch (choice 1) transcribed in self_stance.c from v0.6 leonida06-menu.elf @ 0x9c202/0x8ce49 (resolver 0xaccc70, controller 0x411500, setter 0x2b2b600, all naked calls without bias); Action mode (choice 2) already runs in self_effects.c; test_self_stance */
    {.type = 2, .label = "Thin body (squeeze through gaps)", .value = &g_selfThinBody}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x9c1bf; test_thin_body_mute_pain_action_mode */
    {.type = 2, .label = "Mute pain sounds", .value = &g_selfMutePain}, /* effect: connected; v0.6 leonida06-menu.elf @ 0x9c1e5; test_thin_body_mute_pain_action_mode */
    {.type = 4, .label = "Noise (?)", .value = &g_selfNoise, .min = 0, .max = 4, .names = kSelfNoise}, /* effect: connected; v0.6 0x19c2f1.c @ 0x9c30b/0x9c330; test_noise */
    {.type = 2, .label = "Keep model after death", .value = &g_selfKeepModel}, /* effect: connected; v0.6 0x13e60e.c @ 0x40b76/0x41020; test_keep_model_after_death; queues Model Changer */
    {.type = 3, .label = "Damage pack #", .value = &g_selfDamagePack, .min = 0, .max = 1066, .step = 1}, /* effect: connected; v0.6 0x13e60e.c @ 0x3ed16; test_damage_pack_uses_registry_index; input to Apply damage pack */
    {.type = 0, .action = 58, .arg = 258, .label = "Apply damage pack"}, /* effect: connected; v0.6 0x13e60e.c @ 0x3efa7; test_damage_pack_uses_registry_index */
    {.type = 0, .action = 58, .arg = 259, .label = "Clear blood"}, /* effect: connected; v0.6 0x13e60e.c @ 0x3edea; test_clean_player_and_clear_blood */
};

/* v0.6 p112: walking on water/air and flight. */
const MenuItem kSelfFlight[7] __attribute__((section(".table.kSelfFlight"), used)) = {
    {.type = 4, .label = "Walk on", .value = &g_selfWalkOn, .min = 0, .max = 2, .names = kSelfWalkOn}, /* effect: needs verified surface query results and a placement ABI for water and air, including leaving the mode */
    {.type = 2, .label = "Magic carpet (air + board)", .value = &g_selfMagicCarpet}, /* effect: needs the board model/attach/detach lifecycle and the air placement ABI */
    {.type = 2, .label = "Jetpack (Superman keys)", .value = &g_selfJetpack}, /* effect: needs the flight placement and effect lifecycle, including detach/cleanup on ped change */
    {.type = 0, .action = 58, .arg = 260, .label = "Smash (lift, then slam)"}, /* effect: needs the exact lift/slam velocity constants and both target filters for the timed request (0x104) (0x13e60e.c @ 0x3e60e, lines 439..441 and 1866..1939; 0x19c479.c @ 0x9c479) */
    {.type = 2, .label = "Psychokinesis (cars float round me)", .value = &g_selfPsychokinesis}, /* effect: needs the vehicle eligibility list and exact target/velocity packing for the timed float loop (0x13e60e.c @ 0x3e60e, branch at line 1941) */
    {.type = 0, .action = 58, .arg = 265, .label = "Throw the floating cars"}, /* effect: needs the launch phase operands and owned vehicle selection; a successful request alone only sets the throw flag (0x109) (0x13e60e.c @ 0x3e60e, lines 479..482 and 1940 onward) */
    {.type = 2, .label = "Sink in water (infinite breath)", .value = &g_selfSinkWater}, /* effect: needs the packed water-ray result and proven ped-placement ABI; Infinite breath is a separate effect (0x13e60e.c @ 0x406be..0x40774) */
};

/* Page registry, in menu order. Counts are the v0.6 row counts. */
const SelfPageRow kSelfPages[8] __attribute__((section(".table.kSelfPages"), used)) = {
    {OL_SELF_PAGE, 10, "Self Menu", kSelf},
    {OL_SELF_HEALTH_PAGE, 17, "Health & body", kSelfHealth},
    {OL_SELF_MOVE_PAGE, 9, "Movement", kSelfMove},
    {OL_SELF_ABILITIES_PAGE, 12, "Abilities", kSelfAbilities},
    {OL_SELF_STEALTH_PAGE, 5, "Stealth & invisibility", kSelfStealth},
    {OL_SELF_POSSESS_PAGE, 9, "Possess, clone, forcefield", kSelfPossess},
    {OL_SELF_LOOK_PAGE, 9, "Body, look, sound", kSelfLook},
    {OL_SELF_FLIGHT_PAGE, 7, "Walk on water / air, flight", kSelfFlight},
};