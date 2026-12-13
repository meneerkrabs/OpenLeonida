/* Original p37 order, excluding seven rows already on the reconstruction's vehicle pages.
 * Struct addresses below are v0.6 ELF virtual addresses (row table + RELR).
 * Requests with unproven effects intentionally have no native call. */
#include "vehx_menu.h"
#ifdef __APPLE__
#define TABLE(name) __attribute__((used))
#else
#define TABLE(name) __attribute__((section(".table." #name), used))
#endif

static const char* const kVehxSpeedometerNames[] TABLE(kVehxSpeedometerNames) = {"Off", "km/h", "mph"};
static const char* const kVehxMaxLookNames[] TABLE(kVehxMaxLookNames) = {"Chrome paint", "Chrome (shop)", "Chrome wrap", "Gold wrap"};
static const char* const kVehxNeonNames[] TABLE(kVehxNeonNames) = {"Off", "Red", "Green", "Blue", "Pink", "Purple", "White", "Cyan", "Yellow", "Orange", "Rainbow"};
static const char* const kVehxLightsNames[] TABLE(kVehxLightsNames) = {"Auto", "Off", "On"};
static const char* const kVehxDoorNames[] TABLE(kVehxDoorNames) = {"Open", "Shut", "Break off"};
static const char* const kVehxAllWindowsNames[] TABLE(kVehxAllWindowsNames) = {"Roll down", "Roll up", "Smash", "Remove glass"};

static const MenuItem kVehxRows[] TABLE(kVehxRows) = {
    {.type = 0, .action = 53, .arg = 7, .label = "Spawn by name (type it)"}, /* 0xc2c80 */
    {.type = 1, .page = 132, .label = "Spawn Options Menu"}, /* 0xc2cc0 */
    {.type = 1, .page = VEHX_HANDLING_PAGE, .label = "Handling"}, /* 0xc2d80 */
    {.type = 1, .page = 133, .label = "Stance & wheels"}, /* 0xc2dc0 */
    {.type = 6, .label = "Quick fixes"}, /* 0xc2e00 */
    {.type = 0, .action = 31, .label = "Repair vehicle"}, /* 0xc2e40 */
    {.type = 0, .action = 58, .arg = 529, .label = "Repair car (doors, glass)"}, /* 0xc2e80 */
    {.type = 0, .action = 32, .label = "Fix engine"}, /* 0xc2ec0 */
    {.type = 0, .action = 33, .label = "Refill fuel & charger"}, /* 0xc2f00 */
    {.type = 0, .action = 39, .label = "Flip upright"}, /* 0xc2f40 */
    {.type = 6, .label = "Protection"}, /* 0xc2fc0 */
    {.type = 2, .label = "No visual damage", .value = &g_vehxNoVisualDamage}, /* 0xc3040 */
    {.type = 2, .label = "No contact (pass through cars)", .value = &g_vehxNoContact}, /* 0xc3080 */
    {.type = 2, .label = "Infinite fuel", .value = &g_vehxInfiniteFuel}, /* 0xc3100 */
    {.type = 2, .label = "Auto flip", .value = &g_vehxAutoFlip}, /* 0xc3140 */
    {.type = 2, .label = "Remove tracker (no police)", .value = &g_vehxRemoveTracker}, /* 0xc3180 */
    {.type = 0, .action = 60, .label = "Remove trackers on nearby cars"}, /* 0xc31c0 */
    {.type = 2, .label = "Lock doors", .value = &g_vehxLockDoors}, /* 0xc3200 */
    {.type = 6, .label = "Driving"}, /* 0xc3240 */
    {.type = 2, .label = "Nitro (fire with L3)", .value = &g_vehxNitro}, /* 0xc3280 */
    {.type = 2, .label = "Infinite nitro", .value = &g_vehxInfiniteNitro}, /* 0xc32c0 */
    {.type = 0, .action = 29, .label = "Boost now"}, /* 0xc3300 */
    {.type = 2, .label = "Jump (L3)", .value = &g_vehxJump}, /* 0xc3340 */
    {.type = 2, .label = "Flying car (R1 up, R1 twice glides down)", .value = &g_vehxFlyingCar}, /* 0xc3380 */
    {.type = 3, .label = "Flying top speed", .value = &g_vehxFlyingTopSpeed, .min = 50, .max = 500, .step = 25}, /* 0xc33c0 */
    {.type = 2, .label = "No speed cap (over 335 mph)", .value = &g_vehxNoSpeedCap}, /* 0xc3400 */
    {.type = 3, .label = "R2 boost to (km/h, 0 = off)", .value = &g_vehxR2Boost, .max = 2000, .step = 50}, /* 0xc3440 */
    {.type = 2, .label = "Stick to ground", .value = &g_vehxStickToGround}, /* 0xc3480 */
    {.type = 2, .label = "Drive in air", .value = &g_vehxDriveInAir}, /* 0xc34c0 */
    {.type = 3, .label = "Lift car (m)", .value = &g_vehxLiftCar, .max = 100, .step = 5}, /* 0xc3500 */
    {.type = 2, .label = "Drive on water", .value = &g_vehxDriveOnWater}, /* 0xc3540 */
    {.type = 4, .label = "Speedometer", .value = &g_vehxSpeedometer, .max = 2, .names = kVehxSpeedometerNames}, /* 0xc3580 */
    {.type = 1, .page = 131, .label = "Extras"}, /* 0xc35c0 */
    {.type = 6, .label = "Tuning & look"}, /* 0xc3600 */
    {.type = 2, .label = "Max performance", .value = &g_vehxMaxPerformance}, /* 0xc3640 */
    {.type = 0, .action = 65, .label = "Max out nearby cars (chrome)"}, /* 0xc3680 */
    {.type = 4, .label = "Max out look", .value = &g_vehxMaxLook, .max = 3, .names = kVehxMaxLookNames}, /* 0xc36c0 */
    {.type = 2, .label = "All parts (modded)", .value = &g_vehxAllParts}, /* 0xc3700 */
    {.type = 4, .label = "Neon underglow", .value = &g_vehxNeon, .max = 10, .names = kVehxNeonNames}, /* 0xc3740 */
    {.type = 4, .label = "Lights", .value = &g_vehxLights, .max = 2, .names = kVehxLightsNames}, /* 0xc37c0; vehsub_parts: .text 0x158e4 */
    {.type = 2, .label = "Open doors", .value = &g_vehxOpenDoors}, /* 0xc3800; vehsub_parts: FUN_0016d5d7 */
    {.type = 3, .label = "Door (0 = all)", .value = &g_vehxDoorIndex, .max = 8, .step = 1}, /* 0xc3840; vehsub_parts: .text 0x452a2 */
    {.type = 4, .action = 58, .arg = 522, .label = "Door", .value = &g_vehxDoor, .max = 2, .names = kVehxDoorNames}, /* 0xc3880; vehsub_parts: .text 0x452da */
    {.type = 4, .action = 58, .arg = 525, .label = "All windows", .value = &g_vehxAllWindows, .max = 3, .names = kVehxAllWindowsNames}, /* 0xc38c0 */
    {.type = 1, .page = 134, .label = "Funny car"}, /* 0xc3900 */
    {.type = 2, .label = "Alarm", .value = &g_vehxAlarm}, /* 0xc3940 */
    {.type = 6, .label = "Garage (saved cars)"}, /* 0xc3980 */
    {.type = 0, .action = 51, .label = "Make personal vehicle"}, /* 0xc39c0 */
    {.type = 3, .label = "Garage slot", .value = &g_vehxGarageSlot, .min = 1, .max = 10, .step = 1}, /* 0xc3a00 */
    {.type = 5, .label = "In this slot", .text = "Not available"}, /* 0xc3a40 */
    {.type = 0, .action = 51, .arg = 2, .label = "Save current car here"}, /* 0xc3a80 */
    {.type = 0, .action = 51, .arg = 3, .label = "Spawn saved car"}, /* 0xc3ac0 */
    {.type = 0, .action = 51, .arg = 4, .label = "Clear this slot"}, /* 0xc3b00 */
    {.type = 5, .label = "Garage file", .text = "Not available"}, /* 0xc3b40 */
    {.type = 6, .label = "Destruction"}, /* 0xc3b80 */
    {.type = 0, .action = 34, .label = "Kill engine"}, /* 0xc3bc0 */
    {.type = 0, .action = 35, .label = "Empty fuel"}, /* 0xc3c00 */
    {.type = 0, .action = 36, .label = "Burst tyres"}, /* 0xc3c40 */
    {.type = 0, .action = 37, .label = "Destroy body"}, /* 0xc3c80 */
    {.type = 0, .action = 38, .label = "Explode vehicle"}, /* 0xc3cc0; vehsub_parts: .text 0x181e3..0x1822a */
};

/* p45 has no static row array in v0.6. This is a local status, not a purported v0.6 row. */
/* Local opt-in request only, never persisted. The deck tick validates the driver. */
int32_t g_flatdeckHelm = 0;
static const MenuItem kVehxHandling[] TABLE(kVehxHandling) = {
    {.type = 5, .label = "Handling data", .text = "Dynamic rows not ported"},
    {.type = 2, .label = "Flatdeck helm", .value = &g_flatdeckHelm},
};

const VehxPage kVehxPages[2] TABLE(kVehxPages) = {
    {VEHX_PAGE, "Vehicle Menu", kVehxRows, sizeof kVehxRows / sizeof kVehxRows[0]},
    {VEHX_HANDLING_PAGE, "Handling", kVehxHandling, sizeof kVehxHandling / sizeof kVehxHandling[0]},
};
