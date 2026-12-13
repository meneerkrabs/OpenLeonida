#include "camera_menu.h"

#define TABLE(n) __attribute__((section(".table." #n), used))
#define SUB(s, p) {.type = 1, .page = (p), .label = (s)}
#define TOG(s, v) {.type = 2, .label = (s), .value = &(v)}
#define SLIDE(s, v, lo, hi, st, dp) \
    {.type = 3, .flags = (dp), .label = (s), .value = &(v), .min = (lo), .max = (hi), .step = (st)}
#define CHOICE(s, v, n) {.type = 4, .label = (s), .value = &(v), .max = sizeof(n)/sizeof((n)[0])-1, .names = (n)}
#define ACT(s, a) {.type = 0, .action = (a), .label = (s)}
#define HEADER(s) {.type = 6, .label = (s)}

/* v0.6 ELF RELR records p96 0xca0e0..0xca260, p83 0xc8b60..0xc8d60,
 * p97 0xca2a0..0xca3e0, p226 0xbcd60..0xbd0a0 (inclusive). */
static const char* const kCameraDriving[] TABLE(kCameraDriving) = {"Off", "Close", "Far", "Very far", "Low & wide"};
static const char* const kCameraShake[] TABLE(kCameraShake) = {"Off", "Hand", "Drunk"};

static const MenuItem kCameraView[] TABLE(kCameraView) = {
    SLIDE("FOV (50 = game)", g_cameraFov, 30, 120, 5, 0), /* request: gameplay camera hook */
    ACT("Reset FOV", 59),
    SUB("Camera", CAMERA_MODE_PAGE),
    [3] = {0}, /* delegates to kMisc[0] */
    HEADER("Gameplay camera"),
    CHOICE("Driving camera", g_cameraDriving, kCameraDriving), /* request: gameplay camera hook */
    TOG("First person in vehicles (?)", g_cameraFirstPersonVehicle), /* request: gameplay camera hook */
};

static const MenuItem kCameraMode[] TABLE(kCameraMode) = {
    TOG("Free cam (Square: land there)", g_cameraFree), /* request: context, input and safe freeze/landing */
    TOG("Top-down cam (up = aim, red line)", g_cameraTop), /* camera only; aim input and line not ported */
    SLIDE("Top-down height (m)", g_cameraHeight, 5, 200, 5, 0),
    TOG("Wardrobe cam (on foot, frozen)", g_cameraWardrobe), /* request: context, freeze and restore */
    TOG("Orbit cam (360)", g_cameraOrbit),
    SLIDE("Orbit distance (m, no collision)", g_cameraDistance, 2, 30, 1, 0),
    SLIDE("Orbit speed (deg/s)", g_cameraSpeed, -90, 90, 5, 0),
    CHOICE("Camera shake", g_cameraShake, kCameraShake),
    SLIDE("Shake amount", g_cameraAmount, 1, 30, 1, 1),
};

static const MenuItem kCameraScreen[6] TABLE(kCameraScreen) = {
    /* 0..3 delegate to kPostFx in the original p97 order. */
    [4] = TOG("Night vision", g_cameraNightVision),
    TOG("Night vision goggles", g_cameraGoggles), /* request: wardrobe equip and restore */
};

static const MenuItem kCameraGrading[] TABLE(kCameraGrading) = {
    ACT("Reset defaults", 69),
    SLIDE("Exposure", g_cameraExposure, -100, 100, 2, 0),
    SLIDE("Contrast", g_cameraContrast, -100, 100, 2, 0),
    SLIDE("Highlights", g_cameraHighlights, -100, 100, 2, 0),
    SLIDE("Shadows", g_cameraShadows, 0, 100, 1, 0),
    SLIDE("Saturation", g_cameraSaturation, 0, 100, 1, 0),
    SLIDE("Sharpness", g_cameraSharpness, 0, 100, 1, 0),
    SLIDE("Grain", g_cameraGrain, 0, 100, 1, 0),
    SLIDE("Temperature", g_cameraTemperature, -100, 100, 2, 2),
    SLIDE("Tint", g_cameraTint, -100, 100, 2, 2),
    SLIDE("Gamma", g_cameraGamma, 0, 100, 1, 0),
    SLIDE("Lens flare", g_cameraLensFlare, 0, 100, 1, 0),
    SLIDE("Bloom", g_cameraBloom, 0, 100, 1, 0),
    SLIDE("Chromatic aberration", g_cameraChromatic, 0, 100, 1, 0),
};

#define PAGE(id, name, rows) {(id), (int32_t)(sizeof(rows) / sizeof((rows)[0])), (name), (rows)}
const CameraPageRow kCameraPages[CAMERA_PAGE_COUNT] TABLE(kCameraPages) = {
    PAGE(CAMERA_VIEW_PAGE, "View & Camera", kCameraView),
    PAGE(CAMERA_MODE_PAGE, "Camera", kCameraMode),
    PAGE(CAMERA_SCREEN_PAGE, "Screen Effects", kCameraScreen),
    PAGE(CAMERA_GRADING_PAGE, "Effects Menu", kCameraGrading),
};
