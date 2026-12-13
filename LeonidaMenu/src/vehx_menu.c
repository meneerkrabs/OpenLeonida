#include "vehx_menu.h"
#include "ship_deck.h"
#include "vehx_effects.h"

int32_t g_vehxNoVisualDamage; /* v0.6 0x156ed0 */
int32_t g_vehxNoContact; /* v0.6 0x156ed8 */
int32_t g_vehxInfiniteFuel; /* v0.6 0x184ea0 */
int32_t g_vehxAutoFlip; /* v0.6 0x156ebc */
int32_t g_vehxRemoveTracker = 1; /* v0.6 0x1193f0 */
int32_t g_vehxLockDoors; /* v0.6 0x156eb8 */
int32_t g_vehxNitro; /* v0.6 0x156f04 */
int32_t g_vehxInfiniteNitro; /* v0.6 0x156f08 */
int32_t g_vehxJump; /* v0.6 0x184ea4 */
int32_t g_vehxFlyingCar; /* v0.6 0x184ea8 */
int32_t g_vehxFlyingTopSpeed = 200; /* v0.6 0x11a0e8 */
int32_t g_vehxNoSpeedCap; /* v0.6 0x184eac */
int32_t g_vehxR2Boost; /* v0.6 0x184eb0 */
int32_t g_vehxStickToGround; /* v0.6 0x156f0c */
int32_t g_vehxDriveInAir; /* v0.6 0x157fac */
int32_t g_vehxLiftCar; /* v0.6 0x158080 */
int32_t g_vehxDriveOnWater; /* v0.6 0x157fb0 */
int32_t g_vehxSpeedometer; /* v0.6 0x184eb4 */
int32_t g_vehxMaxPerformance; /* v0.6 0x184eb8 */
int32_t g_vehxMaxLook; /* v0.6 0x1415cc */
int32_t g_vehxAllParts; /* v0.6 0x156dc0 */
int32_t g_vehxNeon; /* v0.6 0x184ebc */
int32_t g_vehxLights; /* v0.6 0x156eb4 */
int32_t g_vehxOpenDoors; /* v0.6 0x156eac */
int32_t g_vehxDoorIndex; /* v0.6 0x184190 */
int32_t g_vehxDoor; /* v0.6 0x18418c */
int32_t g_vehxAllWindows; /* v0.6 0x184194 */
int32_t g_vehxAlarm; /* v0.6 0x156eb0 */
int32_t g_vehxGarageSlot = 1; /* v0.6 0x11a0ec */

static const VehxPage* lookup(int32_t page)
{
    for (unsigned i = 0; i < sizeof kVehxPages / sizeof kVehxPages[0]; ++i)
        if (kVehxPages[i].page == page) return &kVehxPages[i];
    return 0;
}

int vehx_menu_page(int32_t page) { return lookup(page) != 0; }
int32_t vehx_menu_count(int32_t page)
{
    const VehxPage* p = lookup(page);
    return p ? p->count : 0;
}
int vehx_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const VehxPage* p = lookup(page);
    (void)label;
    if (!p || !item || row < 0 || row >= p->count) return 0;
    *item = p->items[row];
    if (page == VEHX_HANDLING_PAGE && row == 0) {
        switch (ship_deck_flatdeck_status()) {
#define HELM_STATE(key) case FLATDECK_##key: item->label = "Helm status: " #key; break
            HELM_STATE(OFF); HELM_STATE(ON); HELM_STATE(EXITED); HELM_STATE(NOT_DRIVER);
            HELM_STATE(WRONG_MODEL); HELM_STATE(NOT_VEHICLE); HELM_STATE(CONFLICT);
            HELM_STATE(INVALID); HELM_STATE(BLOCKED_HEADING);
#undef HELM_STATE
            default: item->label = "Helm status: UNKNOWN";
        }
        item->text = "";
    }
    return 1;
}
const char* vehx_menu_title(int32_t page)
{
    const VehxPage* p = lookup(page);
    return p ? p->title : 0;
}
bool vehx_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    return vehx_effects_post(page, action, arg) != 0;
}
void vehx_menu_tick(void) { vehx_effects_tick(); }
