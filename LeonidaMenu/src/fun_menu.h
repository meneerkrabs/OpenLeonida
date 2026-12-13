#ifndef LEONIDA_FUN_MENU_H
#define LEONIDA_FUN_MENU_H

#include "types.h"

/* Open page ids for the v0.6 Fun Menu (v0.6 pages 78 and 190/209-212). */
#define FUN_MENU_PAGE 60           /* v0.6 p78  Fun Menu */
#define FUN_MENU_CHAOS_PAGE 61     /* v0.6 p209 Chaos & zombies */
#define FUN_MENU_NEARBY_PAGE 62    /* v0.6 p210 Nearby peds & vehicles */
#define FUN_MENU_INSANITY_PAGE 63  /* v0.6 p211 Insanity */
#define FUN_MENU_WORLD_PAGE 64     /* v0.6 p212 World & sky */
#define FUN_MENU_ALIEN_PAGE 65     /* v0.6 p190 Alien & UFO */
#define FUN_MENU_PAGE_COUNT 6

#define FUN_MENU_TITLE "Fun Menu"
#define FUN_MENU_CHAOS_TITLE "Chaos & zombies"
#define FUN_MENU_NEARBY_TITLE "Nearby peds & vehicles"
#define FUN_MENU_INSANITY_TITLE "Insanity"
#define FUN_MENU_WORLD_TITLE "World & sky"
#define FUN_MENU_ALIEN_TITLE "Alien & UFO"

/* Row state for tables/menu_fun.c: one int32 slot per toggle (type 2), slider (type 3)
 * and choice (type 4). These are the menu's own values, not game addresses. A future
 * effect implementation reads them; until then they only remember the player's pick.
 * fun_menu.c owns the defaults and fun_menu_reset(). */
extern int32_t g_funDrunkMode;
extern int32_t g_funChaosMode;
extern int32_t g_funMassacre;
extern int32_t g_funJumpAround;
extern int32_t g_funLightningStorm;
extern int32_t g_funZombieMode;
extern int32_t g_funEveryoneFlees;
extern int32_t g_funStripLoop;
extern int32_t g_funDiscoLights;
extern int32_t g_funLaunchLoop;
extern int32_t g_funCrazyTraffic;
extern int32_t g_funMagnetMode;
extern int32_t g_funPinballMode;
extern int32_t g_funNoGravity;
extern int32_t g_funMeteorShower;
extern int32_t g_funFireworks;
extern int32_t g_funMoneyRain;
extern int32_t g_funBlackHole;
extern int32_t g_funBlackHoleAim;
extern int32_t g_funFlyUfo;

/* sliders (default in parentheses) */
extern int32_t g_funAuraRange; /* Aura range m, default 10 */
extern int32_t g_funChaosEvery; /* Chaos every (s), default 10 */
extern int32_t g_funZombieCount; /* Zombies, default 10 */
extern int32_t g_funNearbyRadius; /* Nearby radius (m), default 30 */
extern int32_t g_funBlackHoleStrength; /* Black hole strength, default 50 */

/* v0.6 type-4 choice slots; option lists are in tables/menu_fun.c */
extern int32_t g_funSlowMotion; /* Slow motion */
extern int32_t g_funLightAura; /* Light aura */
extern int32_t g_funPedChaos; /* Ped chaos */
extern int32_t g_funWaypointBlasts; /* Waypoint blasts */
extern int32_t g_funBloodGore; /* Blood & gore */

/* Back to the defaults in fun_menu.c (all toggles and choices zero, slider defaults). */
void fun_menu_reset(void);
/* Number of toggles currently on, for tests and a future status row. */
int fun_menu_active_count(void);

#endif
