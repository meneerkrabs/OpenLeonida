/* Leonida v0.6 Weapon Menu: every row of p46 and of the five pages its rows open (p220 Inventory, p221 Aimbot,
 * p222 Bullets, p223 Fun guns, p82 Gun modes and aim), in v0.6 order with the v0.6 type/action/arg. Hand
 * written, same MenuItem layout as the generated tables; page ids and the state the rows point at are in
 * weapon_menu.h. Rows write g_weapon or post a request; the script tick applies the implemented effects.
 * Remaining work is marked "effect: needs ...". */
#include "tables.h"
#include "weapon_menu.h"

/* Choice lists of the v0.6 type-4 rows, in v0.6 order, and (further down) the slider min/max/step: both are the
 * ones of the v0.6 menu image, read by tools/v06_row_metadata.py (output: parity/v06/row-metadata.json, pages 46,
 * 220-223, 82). The address is the names array in the v0.6 image; every list is static there, none is filled at
 * run time. Each ends in a 0 slot, so max = count - 1. kExplosiveBullets is the array the Self page's "Explode
 * myself" row uses as well. */
/* v0.6 0xc4000, 11 options: p46 row 15 */
static const char* const kCrosshairStyle[] = {
    "Game", "None", "Dot", "Simple", "Pistol", "Auto", "Shotgun", "Sniper", "Rocket launcher", "Grenade launcher",
    "Centre dot",
    0,
};
/* v0.6 0xcfa40, 2 options: p221 row 2 */
static const char* const kSilentAimMode[] = {"Normal", "Knock down", 0};
/* v0.6 0xcfa50, 2 options: p221 row 3 */
static const char* const kAimAt[] = {"Head", "Body", 0};
/* v0.6 0xc7960, 29 options: p222 row 0 */
static const char* const kExplosiveBullets[] = {
    "Off", "Grenade", "Sticky bomb", "Molotov", "Big fire", "Hi-octane", "Car", "Plane", "Petrol pump", "Train",
    "Tanker", "Truck", "Helicopter", "Boat", "Rocket", "Torpedo", "Dynamite", "Dynamite stack", "Lightning",
    "Firework", "Gas canister", "Lantern", "Smoke", "Tear gas", "Steam", "Flame jet", "Water jet", "Extinguisher",
    "Bird crap",
    0,
};
/* v0.6 0xcfd20, 6 options: p222 row 7 */
static const char* const kBulletType[] = {"Off", "Rocket", "Grenade", "Flare", "Stun", "Spear", 0};
/* v0.6 0xcff50, 10 options: p223 row 5 */
static const char* const kShootPeds[] = {
    "Off", "Person", "Dog", "Cat", "Pig", "Chicken", "Alligator", "Flamingo", "Pelican", "Deer",
    0,
};
/* v0.6 0xc8550, 14 options: p82 row 5 */
static const char* const kGunMode[] = {
    "Off", "Delete", "Force", "Revive", "Repair", "Info", "Grapple", "Paint", "Open doors", "Duplicate", "Objects",
    "Magnet", "Tether", "Speed (aim)",
    0,
};
/* v0.6 0xc85c0, 3 options: p82 row 8 */
static const char* const kSlowMoAim[] = {"Off", "While aiming", "While shooting", 0};
/* v0.6 0xc85e0, 8 options: p82 row 14 */
static const char* const kLaserColour[] = {"Red", "Green", "Blue", "White", "Yellow", "Pink", "Cyan", "Orange", 0};
/* v0.6 0xc8620, 12 options: p82 row 16 */
static const char* const kImpactFx[] = {
    "Off", "Firework", "Flashbang", "RPG blast", "Sparks", "Electric", "Embers", "Blood burst", "Glass", "Dust",
    "Sand", "Water",
    0,
};

/* v0.6 p46. Rows 1, 2 and 4 open p47, p225 and p100, whose rows are not part of the weapon dump and have no
 * page id here; they stay focusable without a target (MENU_ITEM_BROWSE) instead of linking to a page that
 * does not exist. The three submenus with rows follow as v0.6 type 1 rows. */
const MenuItem kWeaponMenu[WEAPON_MENU_ROWS] __attribute__((section(".table.kWeaponMenu"), used)) = {
    {.type = MENU_ITEM_BROWSE, .label = "Give weapon"},
    {.type = MENU_ITEM_BROWSE, .label = "All weapons & variants"},
    /* weapon_give_tick: v0.6 prompt id 2 (.text 0x1cc27 -> open_osk 0x6662a, "Weapon name"); text -> hash -> kWeaponList -> give pair (elf 0x2fe12..0x2feba) */
    {0, 0, 53, 0, 2, "Type weapon name", 0, 0, 0, 0, 0, 0, 0},
    {.type = MENU_ITEM_BROWSE, .label = "Weapon Editor (held gun)"},
    {1, WEAPON_INVENTORY_PAGE, 0, 0, 0, "Inventory", 0, 0, 0, 0, 0, 0, 0},
    {1, WEAPON_AIMBOT_PAGE, 0, 0, 0, "Aimbot", 0, 0, 0, 0, 0, 0, 0},
    {1, WEAPON_BULLETS_PAGE, 0, 0, 0, "Bullets", 0, 0, 0, 0, 0, 0, 0},
    {1, WEAPON_FUNGUNS_PAGE, 0, 0, 0, "Fun guns", 0, 0, 0, 0, 0, 0, 0},
    {1, WEAPON_GUNMODES_PAGE, 0, 0, 0, "Gun modes and aim", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Ammo", 0, 0, 0, 0, 0, 0, 0},
    /* weapon_effects_tick: v0.6 .text 0x18fee */
    {2, 0, 0, 0, 0, "Infinite ammo", (int32_t *)&g_weapon.infiniteAmmo, 0, 0, 0, 0, 0, 0},
    /* weapon_effects_tick: v0.6 .text 0x19058 */
    {2, 0, 0, 0, 0, "No reload", (int32_t *)&g_weapon.noReload, 0, 0, 0, 0, 0, 0},
    /* weapon_effects_tick: v0.6 .text 0x18a13 -> FUN_00168e48 */
    {0, 0, 41, 0, 1, "Max ammo", 0, 0, 0, 0, 0, 0, 0},
    /* weapon_effects_tick: v0.6 .text 0x18962 */
    {0, 0, 41, 0, 2, "Refill clip", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Crosshair", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; xhair_style_tick owns widget lookup and style restore (0x9f081, 0x68501) */
    {4, 0, 0, 0, 0, "Crosshair style", (int32_t *)&g_weapon.crosshairStyle, 0, 10, 0, 0, kCrosshairStyle, 0},
};

/* v0.6 p220 Inventory: what the player owns and carries, the loadout slots and the parachute.
 * v0.6 row 0 (action 41/3, "Give all weapons") is retired: v0.7.1 removed it after reports of stalled story
 * progress, and "Give as pickup" drops one selected weapon instead of renaming it (docs/V071-DELTA.md).
 * No row here, and weapon_menu.c records no request for 41/3. */
const MenuItem kWeaponInventory[WEAPON_INVENTORY_ROWS] __attribute__((section(".table.kWeaponInventory"), used)) = {
    /* effect: needs trace .text 0x189ed to the list of moved handles and the source of their original transforms. */
    {0, 0, 41, 0, 5, "Put moved weapons back", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs separate the pending flag at .text 0x18f01 from the 0x390fc ammo cleanup; prove the owned-set mutation and non-removable items. */
    {0, 0, 41, 0, 4, "Remove all weapons (reset owned)", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace .text 0x18f58 to the source of the original owned set and prove the restore transaction. */
    {0, 0, 41, 0, 7, "Reset owned weapons", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Guns on you", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_loadout_tick saves both limits and restores only the same owner (.text 0x38512/0x38534) */
    {2, 0, 0, 0, 0, "Carry every gun", (int32_t *)&g_weapon.carryEveryGun, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_loadout_tick: current owner list and eight-slot equip (0x18a3b, 0x18ed6) */
    {0, 0, 41, 0, 6, "Next carried gun", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Loadout", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_loadout_tick: save nonempty owned bitset after a stable model check (0x3eefe..0x3ef3b) */
    {0, 0, 58, 0, 774, "Save loadout", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_loadout_tick: restore missing saved items only, via 0x6e25d rather than a context swap */
    {0, 0, 58, 0, 775, "Restore loadout", 0, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Parachute", 0, 0, 0, 0, 0, 0, 0},
    /* v0.6 functions/0x13e60e.c category 3/sub 2 calls functions/0x19b6b6.c, .text 0x9b6b6..0x9b739. */
    {0, 0, 58, 0, 770, "Give parachute", 0, 0, 0, 0, 0, 0, 0},
    /* v0.6 functions/0x195f54.c .text 0x96380..0x963ec: periodic inventory check and capped refill. */
    {2, 0, 0, 0, 0, "Infinite parachutes", (int32_t *)&g_weapon.infiniteParachutes, 0, 0, 0, 0, 0, 0},
};

/* v0.6 p221 Aimbot: the aim helpers and what they may target. */
const MenuItem kWeaponAimbot[WEAPON_AIMBOT_ROWS] __attribute__((section(".table.kWeaponAimbot"), used)) = {
    /* effect: needs follow .text 0xaeee to the L2 gate and find the exact camera writes and release behavior. */
    {2, 0, 0, 0, 0, "Aimbot (hold L2)", (int32_t *)&g_weapon.aimbotHold, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace .text 0xb07f/0xb188 to the shot-direction override and its reset on the next shot. */
    {2, 0, 0, 0, 0, "Silent aim", (int32_t *)&g_weapon.silentAim, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace the mode branch at .text 0xb695; identify the extra knockdown call and actual target handle. */
    {4, 0, 0, 0, 0, "Silent aim mode", (int32_t *)&g_weapon.silentAimMode, 0, 1, 0, 0, kSilentAimMode, 0},
    /* effect: needs a console run; deels: weapon_aimbot2.c aim_point (FUN_00168371) takes the aim point at the 0.2 / 0.65 height fraction of the target's matrix (kAimFraction, table 0xd4af0, v0.6 0x683a2), which is v0.6's own fallback at 0x6846a; the skeleton bone branch 0x683a7..0x68465 (bone-name cache FUN_0015b716) is not ported; test_weapon_aimbot2 */
    {4, 0, 0, 0, 0, "Aim at", (int32_t *)&g_weapon.aimAt, 0, 1, 0, 0, kAimAt, 0},
    {6, 0, 0, 0, 0, "Targets", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace the animal discriminator and its interaction with the other filters at .text 0x6814a. */
    {2, 0, 0, 0, 0, "Target animals", (int32_t *)&g_weapon.targetAnimals, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace the police test at .text 0x68297 to a proven model or relationship classifier. */
    {2, 0, 0, 0, 0, "Target police", (int32_t *)&g_weapon.targetPolice, 0, 0, 0, 0, 0, 0},
    /* effect: needs resolve the occupant test at .text 0x68181 and verify selection still uses the occupant rather than the vehicle. */
    {2, 0, 0, 0, 0, "Target people in vehicles", (int32_t *)&g_weapon.targetVehicleOccupants, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Recoil", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_handling_tick saves, zeroes and restores the bounded field map and recoil registry (0xaf6b, 0x68473) */
    {2, 0, 0, 0, 0, "No recoil", (int32_t *)&g_weapon.noRecoil, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_handling_tick owns a separate sway halfword (0xaf6b, 0x68473) */
    {2, 0, 0, 0, 0, "No sway", (int32_t *)&g_weapon.noSway, 0, 0, 0, 0, 0, 0},
};

/* v0.6 p222 Bullets: what a bullet does on impact and how it is fired. */
const MenuItem kWeaponBullets[WEAPON_BULLETS_ROWS] __attribute__((section(".table.kWeaponBullets"), used)) = {
    /* weapon_gameplay_tick: v0.6 .text 0x192f7..0x19421; ADD_OWNED_EXPLOSION */
    {4, 0, 0, 0, 0, "Explosive bullets", (int32_t *)&g_weapon.explosiveBullets, 0, 28, 0, 0, kExplosiveBullets, 0},
    /* weapon_gameplay_tick: v0.6 v06-disasm.txt .text 0x19427..0x19524; functions/0x15c049.c at 0x15c049 */
    {2, 0, 0, 0, 0, "One shot kill", (int32_t *)&g_weapon.oneShotKill, 0, 0, 0, 0, 0, 0},
    /* weapon_gameplay_tick: v0.6 v06-disasm.txt .text 0x191ba..0x1924d and 0x1958d..0x196a4; functions/0x15c18a.c */
    {2, 0, 0, 0, 0, "Rapid fire (hold R2)", (int32_t *)&g_weapon.rapidFire, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Explosions", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs follow the shared flag read at .text 0x20a66 through 0x20e45 and identify which engine state is changed and restored. */
    {2, 0, 0, 0, 0, "No explosion effects", (int32_t *)&g_weapon.noExplosionFx, 0, 0, 0, 0, 0, 0},
    /* effect: needs follow the shared flag read at .text 0x20a7a through 0x20e45 and identify the shake field and its saved value. */
    {2, 0, 0, 0, 0, "No explosion camera shake", (int32_t *)&g_weapon.noExplosionShake, 0, 0, 0, 0, 0, 0},
    /* effect: needs prove eligible entity and ground hit separately in functions/0x195f54.c lines 1098-1108; resolve all predicates in functions/0x19d113.c. */
    {2, 0, 0, 0, 0, "Fire ammo (hit point burns)", (int32_t *)&g_weapon.fireAmmo, 0, 0, 0, 0, 0, 0},
    /* effect: needs decode the five asset hashes and fallback at .text 0x984c6..0x98916 and prove when existing projectiles are replaced. */
    {4, 0, 0, 0, 0, "Bullet type", (int32_t *)&g_weapon.bulletType, 0, 5, 0, 0, kBulletType, 0},
};

/* v0.6 p223 Fun guns: guns that move, grab or punch. Slider min/max/step are the v0.6 ones. */
const MenuItem kWeaponFunGuns[WEAPON_FUNGUNS_ROWS] __attribute__((section(".table.kWeaponFunGuns"), used)) = {
    /* weapon_gameplay_tick: v0.6 v06-disasm.txt .text 0x196a9..0x19743; functions/0x15e809.c at 0x15e809 */
    {2, 0, 0, 0, 0, "Teleport gun", (int32_t *)&g_weapon.teleportGun, 0, 0, 0, 0, 0, 0},
    /* effect: needs recover the model selection, streaming and spawn completion after the hit branch at .text 0x1974e. */
    {2, 0, 0, 0, 0, "Shoot vehicles", (int32_t *)&g_weapon.shootVehicles, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: R2 acquisition, held identity check and release (0x39432) */
    {2, 0, 0, 0, 0, "Gravity gun (hold R2)", (int32_t *)&g_weapon.gravityGun, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; fx2_hole_tick: share one bounded field with Fun (0x39b85) */
    {2, 0, 0, 0, 0, "Black hole", (int32_t *)&g_weapon.blackHole, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; fx2_hole_tick: 1..10 via fx2_bh_step on the weapon field (0x39c89..0x39cb6) */
    {3, 0, 0, 0, 0, "Black hole strength", (int32_t *)&g_weapon.blackHoleStrength, 1, 10, 1, 0, 0, 0},
    /* effect: needs recover the choice-to-model table and the streaming/spawn completion paths at .text 0x39fc6 and 0x3a939. */
    {4, 0, 0, 0, 0, "Shoot peds", (int32_t *)&g_weapon.shootPeds, 0, 9, 0, 0, kShootPeds, 0},
    /* effect: needs distinguish ground hits from projected endpoints at .text 0x3a94b/0x3ab81 and trace shared aim-state read at 0x96341. */
    {2, 0, 0, 0, 0, "Shoot anywhere", (int32_t *)&g_weapon.shootAnywhere, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Gravity gun", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: release impulse on the retained handle (0x39b40) */
    {3, 0, 0, 0, 0, "Launch power", (int32_t *)&g_weapon.launchPower, 1, 20, 1, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: acquisition cap, separate hold distance (0x3952c, 0x39a16) */
    {3, 0, 0, 0, 0, "Grab reach (m)", (int32_t *)&g_weapon.grabReach, 20, 300, 10, 0, 0, 0},
    /* effect: needs a console run; weapon_gravity_filter: suppress L1/R1 only during a grab; raw input drives distance (0x394fc, 0x4952b) */
    {2, 0, 0, 0, 0, "Pull in / out (L1 / R1)", (int32_t *)&g_weapon.pullInOut, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Melee", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: attributed melee damage and ped impulse (0x3a439/0x3b4bb) */
    {2, 0, 0, 0, 0, "Super punch", (int32_t *)&g_weapon.superPunch, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: bounded melee impulse (0x3a4a6/0x3b54d) */
    {3, 0, 0, 0, 0, "Punch power", (int32_t *)&g_weapon.punchPower, 1, 10, 1, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: one owned explosion per attributed damage event (0x3a442/0x3b4a2) */
    {2, 0, 0, 0, 0, "Explosive punch", (int32_t *)&g_weapon.explosivePunch, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; weapon_gameplay_tick: kill only the attributed melee target (0x3a41d/0x3b456) */
    {2, 0, 0, 0, 0, "One hit kill (melee)", (int32_t *)&g_weapon.oneHitMelee, 0, 0, 0, 0, 0, 0},
};

/* v0.6 p82 Gun modes and aim: what the shot spawns, how aiming behaves and how the muzzle looks. */
const MenuItem kWeaponGunModes[WEAPON_GUNMODES_ROWS] __attribute__((section(".table.kWeaponGunModes"), used)) = {
    {6, 0, 0, 0, 0, "Bullets", 0, 0, 0, 0, 0, 0, 0},
    /* weapon_ballistics_tick: v0.6 .text 0x98948..0x98a0d + 0x9718a..0x971c4 */
    {2, 0, 0, 0, 0, "Airstrike gun (shoot > 10 m)", (int32_t *)&g_weapon.airstrikeGun, 0, 0, 0, 0, 0, 0},
    /* effect: needs recover muzzle, weapon filter and randomized offsets for all nine extra projectiles in functions/0x195f54.c lines 1117-1157. */
    {2, 0, 0, 0, 0, "Tenfold bullets", (int32_t *)&g_weapon.tenfoldBullets, 0, 0, 0, 0, 0, 0},
    /* effect: needs recover projectile ownership at .text 0x96624, the steering call and lifetime/reset at 0x988d9. */
    {2, 0, 0, 0, 0, "Guided rocket", (int32_t *)&g_weapon.guidedRocket, 0, 0, 0, 0, 0, 0},
    {6, 0, 0, 0, 0, "Gun modes", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs decode the dispatcher at .text 0x960b1 choice by choice; prove entity prerequisites and cleanup when switched off. */
    {4, 0, 0, 0, 0, "Gun mode", (int32_t *)&g_weapon.gunMode, 0, 13, 0, 0, kGunMode, 0},
    /* effect: needs recover the prop table and random-selection bounds at .text 0x98b5e..0x98b7a and bind to the Objects mode only. */
    {3, 0, 0, 0, 0, "Objects: prop # (0 random)", (int32_t *)&g_weapon.propIndex, 0, 49, 1, 0, 0, 0},
    {6, 0, 0, 0, 0, "Aim", 0, 0, 0, 0, 0, 0, 0},
    /* weapon_gameplay_tick + Self time-scale writer: v0.6 .text 0x9612b..0x961b8 */
    {4, 0, 0, 0, 0, "Slow-mo aim", (int32_t *)&g_weapon.slowMoAim, 0, 2, 0, 0, kSlowMoAim, 0},
    /* weapon_gameplay_tick: v0.6 .text 0x961be..0x96232, Night Vision PostFX */
    {2, 0, 0, 0, 0, "Night vision on aim (L2)", (int32_t *)&g_weapon.nightVisionAim, 0, 0, 0, 0, 0, 0},
    /* weapon_ballistics_tick: v0.6 .text 0x96268..0x9629c, five-slot visibility native */
    {2, 0, 0, 0, 0, "Invisible weapon", (int32_t *)&g_weapon.invisibleWeapon, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace .text 0x9670f/0x969b5 to the firing gate and prevent repeats on invalid or stale targets. */
    {2, 0, 0, 0, 0, "Triggerbot (aim)", (int32_t *)&g_weapon.triggerbot, 0, 0, 0, 0, 0, 0},
    /* effect: needs trace .text 0x9671b/0x96a84 to the snap-specific camera write and its rearm condition. */
    {2, 0, 0, 0, 0, "Aim snap", (int32_t *)&g_weapon.aimSnap, 0, 0, 0, 0, 0, 0},
    /* effect: needs recover muzzle endpoint and draw primitive at .text 0x96c78..0x96f25; prove the L2 and missing-weapon gates. */
    {2, 0, 0, 0, 0, "Laser sight (L2)", (int32_t *)&g_weapon.laserSight, 0, 0, 0, 0, 0, 0},
    /* effect: needs recover the palette at .text 0x96f2e/0x96f39 and prove bounds and RGBA packing. */
    {4, 0, 0, 0, 0, "Laser colour", (int32_t *)&g_weapon.laserColour, 0, 7, 0, 0, kLaserColour, 0},
    {6, 0, 0, 0, 0, "Effects", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs decode the asset table and request/readiness lifecycle in functions/0x195f54.c lines 1110-1113 and functions/0x19d04b.c. */
    {4, 0, 0, 0, 0, "Impact FX", (int32_t *)&g_weapon.impactFx, 0, 11, 0, 0, kImpactFx, 0},
    /* effect: needs recover the R2 gate and repeated effect scheduling at .text 0x960e5/0x96310, including cleanup on release. */
    {2, 0, 0, 0, 0, "Flamethrower (R2)", (int32_t *)&g_weapon.flamethrower, 0, 0, 0, 0, 0, 0},
    /* effect: needs prove the muzzle position and asset request/readiness via functions/0x195f54.c lines 1114-1116 and functions/0x19d04b.c. */
    {2, 0, 0, 0, 0, "Firework muzzle", (int32_t *)&g_weapon.fireworkMuzzle, 0, 0, 0, 0, 0, 0},
};
