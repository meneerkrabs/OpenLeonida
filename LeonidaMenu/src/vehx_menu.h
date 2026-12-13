#ifndef OL_VEHX_MENU_H
#define OL_VEHX_MENU_H
#include "types.h"

enum { VEHX_PAGE = 123, VEHX_HANDLING_PAGE = 124 };
typedef struct VehxPage { int32_t page; const char* title; const MenuItem* items; int32_t count; } VehxPage;
extern const VehxPage kVehxPages[2];

int vehx_menu_page(int32_t page);
int32_t vehx_menu_count(int32_t page);
int vehx_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* vehx_menu_title(int32_t page);
bool vehx_menu_action(int32_t page, uint8_t action, int32_t arg);
void vehx_menu_tick(void);

extern int32_t g_vehxNoVisualDamage;
extern int32_t g_vehxNoContact;
extern int32_t g_vehxInfiniteFuel;
extern int32_t g_vehxAutoFlip;
extern int32_t g_vehxRemoveTracker;
extern int32_t g_vehxLockDoors;
extern int32_t g_vehxNitro;
extern int32_t g_vehxInfiniteNitro;
extern int32_t g_vehxJump;
extern int32_t g_vehxFlyingCar;
extern int32_t g_vehxFlyingTopSpeed;
extern int32_t g_vehxNoSpeedCap;
extern int32_t g_vehxR2Boost;
extern int32_t g_vehxStickToGround;
extern int32_t g_vehxDriveInAir;
extern int32_t g_vehxLiftCar;
extern int32_t g_vehxDriveOnWater;
extern int32_t g_vehxSpeedometer;
extern int32_t g_vehxMaxPerformance;
extern int32_t g_vehxMaxLook;
extern int32_t g_vehxAllParts;
extern int32_t g_vehxNeon;
extern int32_t g_vehxLights;
extern int32_t g_vehxOpenDoors;
extern int32_t g_vehxDoorIndex;
extern int32_t g_vehxDoor;
extern int32_t g_vehxAllWindows;
extern int32_t g_vehxAlarm;
extern int32_t g_vehxGarageSlot;
#endif
