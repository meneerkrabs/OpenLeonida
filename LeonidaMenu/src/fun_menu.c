/* State for the Fun Menu rows in tables/menu_fun.c. Every value is the menu's own
 * int32 slot (no game address); nothing here touches the game. */
#include "fun_menu.h"

int32_t g_funDrunkMode;
int32_t g_funChaosMode;
int32_t g_funMassacre;
int32_t g_funJumpAround;
int32_t g_funLightningStorm;
int32_t g_funZombieMode;
int32_t g_funEveryoneFlees;
int32_t g_funStripLoop;
int32_t g_funDiscoLights;
int32_t g_funLaunchLoop;
int32_t g_funCrazyTraffic;
int32_t g_funMagnetMode;
int32_t g_funPinballMode;
int32_t g_funNoGravity;
int32_t g_funMeteorShower;
int32_t g_funFireworks;
int32_t g_funMoneyRain;
int32_t g_funBlackHole;
int32_t g_funBlackHoleAim;
int32_t g_funFlyUfo;

int32_t g_funAuraRange = 10;
int32_t g_funChaosEvery = 10;
int32_t g_funZombieCount = 10;
int32_t g_funNearbyRadius = 30;
int32_t g_funBlackHoleStrength = 5; /* v0.6 default; range 1..10 */
int32_t g_funSlowMotion;
int32_t g_funLightAura;
int32_t g_funPedChaos;
int32_t g_funWaypointBlasts;
int32_t g_funBloodGore;

void fun_menu_reset(void)
{
	g_funDrunkMode = 0;
	g_funChaosMode = 0;
	g_funMassacre = 0;
	g_funJumpAround = 0;
	g_funLightningStorm = 0;
	g_funZombieMode = 0;
	g_funEveryoneFlees = 0;
	g_funStripLoop = 0;
	g_funDiscoLights = 0;
	g_funLaunchLoop = 0;
	g_funCrazyTraffic = 0;
	g_funMagnetMode = 0;
	g_funPinballMode = 0;
	g_funNoGravity = 0;
	g_funMeteorShower = 0;
	g_funFireworks = 0;
	g_funMoneyRain = 0;
	g_funBlackHole = 0;
	g_funBlackHoleAim = 0;
	g_funFlyUfo = 0;
	g_funSlowMotion = 0;
	g_funLightAura = 0;
	g_funPedChaos = 0;
	g_funWaypointBlasts = 0;
	g_funBloodGore = 0;

	g_funAuraRange = 10;
	g_funChaosEvery = 10;
	g_funZombieCount = 10;
	g_funNearbyRadius = 30;
	g_funBlackHoleStrength = 5;
}

int fun_menu_active_count(void)
{
	return (g_funDrunkMode != 0) +
	       (g_funChaosMode != 0) +
	       (g_funMassacre != 0) +
	       (g_funJumpAround != 0) +
	       (g_funLightningStorm != 0) +
	       (g_funZombieMode != 0) +
	       (g_funEveryoneFlees != 0) +
	       (g_funStripLoop != 0) +
	       (g_funDiscoLights != 0) +
	       (g_funLaunchLoop != 0) +
	       (g_funCrazyTraffic != 0) +
	       (g_funMagnetMode != 0) +
	       (g_funPinballMode != 0) +
	       (g_funNoGravity != 0) +
	       (g_funMeteorShower != 0) +
	       (g_funFireworks != 0) +
	       (g_funMoneyRain != 0) +
	       (g_funBlackHole != 0) +
	       (g_funBlackHoleAim != 0) +
	       (g_funFlyUfo != 0);
}
