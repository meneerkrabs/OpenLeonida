#ifndef OL_CAMERA_MENU_H
#define OL_CAMERA_MENU_H

#include "types.h"

#define CAMERA_VIEW_PAGE 98
#define CAMERA_MODE_PAGE 99
#define CAMERA_SCREEN_PAGE 100
#define CAMERA_GRADING_PAGE 101
#define CAMERA_PAGE_COUNT 4

typedef struct CameraPageRow {
    int32_t page, count;
    const char* title;
    const MenuItem* items;
} CameraPageRow;
extern const CameraPageRow kCameraPages[CAMERA_PAGE_COUNT];

extern int32_t g_cameraFov, g_cameraDriving, g_cameraFirstPersonVehicle;
extern int32_t g_cameraFree, g_cameraTop, g_cameraHeight, g_cameraWardrobe;
extern int32_t g_cameraOrbit, g_cameraDistance, g_cameraSpeed, g_cameraShake, g_cameraAmount;
extern int32_t g_cameraNightVision, g_cameraGoggles;
extern int32_t g_cameraExposure, g_cameraContrast, g_cameraHighlights, g_cameraShadows;
extern int32_t g_cameraSaturation, g_cameraSharpness, g_cameraGrain, g_cameraTemperature;
extern int32_t g_cameraTint, g_cameraGamma, g_cameraLensFlare, g_cameraBloom, g_cameraChromatic;

int camera_menu_page(int32_t page);
int32_t camera_menu_count(int32_t page);
int camera_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* camera_menu_title(int32_t page);
bool camera_menu_action(int32_t page, uint8_t action, int32_t arg);
void camera_menu_tick(void);

#endif
