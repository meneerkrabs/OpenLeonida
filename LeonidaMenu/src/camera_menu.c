#include "camera_menu.h"
#include "camera_effects.h"
#include "tables.h"

/* Initial values from the .data/BSS pointers in the v0.6 RELR rows. */
int32_t g_cameraFov = 50, g_cameraDriving, g_cameraFirstPersonVehicle;
int32_t g_cameraFree, g_cameraTop, g_cameraHeight = 20, g_cameraWardrobe;
int32_t g_cameraOrbit, g_cameraDistance = 6, g_cameraSpeed = 20, g_cameraShake, g_cameraAmount = 10;
int32_t g_cameraNightVision, g_cameraGoggles;
int32_t g_cameraExposure, g_cameraContrast, g_cameraHighlights, g_cameraShadows = 50;
int32_t g_cameraSaturation = 50, g_cameraSharpness, g_cameraGrain, g_cameraTemperature;
int32_t g_cameraTint, g_cameraGamma = 50, g_cameraLensFlare = 50, g_cameraBloom = 50, g_cameraChromatic;

static unsigned pending;

static const CameraPageRow* camera_page(int32_t page)
{
    for (unsigned i = 0; i < CAMERA_PAGE_COUNT; ++i)
        if (kCameraPages[i].page == page) return &kCameraPages[i];
    return 0;
}

int camera_menu_page(int32_t page) { return camera_page(page) != 0; }
int32_t camera_menu_count(int32_t page)
{
    const CameraPageRow* p = camera_page(page);
    return p ? p->count : 0;
}

int camera_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const CameraPageRow* p = camera_page(page);
    (void)label;
    if (!p || row < 0 || row >= p->count || !item) return 0;
    if (page == CAMERA_VIEW_PAGE && row == 3) *item = kMisc[0];
    else if (page == CAMERA_SCREEN_PAGE && row < 4) {
        static const uint8_t indices[] = {5, 7, 6, 8};
        *item = kPostFx[indices[row]];
    } else *item = p->items[row];
    return 1;
}

const char* camera_menu_title(int32_t page)
{
    const CameraPageRow* p = camera_page(page);
    return p ? p->title : 0;
}

bool camera_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    if (arg != 0) return false;
    unsigned bit;
    /* FUN_001ab7a9 jump cases 0xabe31 and 0xabe87 post one-shot reset flags. */
    if (page == CAMERA_VIEW_PAGE && action == 59) bit = 1;
    else if (page == CAMERA_GRADING_PAGE && action == 69) bit = 2;
    else return false;
    __atomic_fetch_or(&pending, bit, __ATOMIC_RELEASE);
    return true;
}

void camera_menu_tick(void)
{
    unsigned bits = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (bits & 1) (void)camera_effects_action(CAMERA_VIEW_PAGE, 59, 0);
    if (bits & 2) (void)camera_effects_action(CAMERA_GRADING_PAGE, 69, 0);
    camera_effects_tick();
}
