#include "camera_menu.h"
#include "patches_menu.h"
#include "esp_menu.h"

#define TABLE(n) __attribute__((section(".table." #n), used))
#define TITLE(s) {.type = 6, .label = (s)}
#define TOGGLE(s, v) {.type = 2, .label = (s), .value = &(v)}
#define SUB(s, p) {.type = 1, .page = (p), .label = (s)}

/* v0.6 p28 RELR records 0xc0da0..0xc15a0. Slots listed in kEspLegacyRows
 * delegate to kEsp instead of copying the existing menu records. */
const int8_t kEspLegacyRows[33] TABLE(kEspLegacyRows) = {
    0, -1, -1, -1, -1, 1, 2, -1, 3, 4, 5, -1, -1, -1, -1, -1, -1,
    -1, -1, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, -1, 16, 17, 18,
};
static const char* const kEspSnapNames[] TABLE(kEspSnapNames) = {"Top", "Centre", "Bottom"};
static const char* const kEspTimeNames[] TABLE(kEspTimeNames) = {"Off", "Slow motion"};

static const MenuItem kEspV06[33] TABLE(kEspV06) = {
    [1] = TITLE("Names"),
    [2] = TOGGLE("Ped model names", g_espPedNames), /* request: name resolution and world-label renderer */
    [3] = TOGGLE("Vehicle names", g_espVehicleNames), /* request: vehicle name resolution and world-label renderer */
    [4] = TOGGLE("Object model hashes", g_espObjectHashes), /* request: verified object walk and world-label renderer */
    [7] = {.type = 4, .label = "Snap line from", .value = &g_espSnapFrom, .max = 2, .names = kEspSnapNames},
    [11] = TITLE("Info above head"),
    [12] = TOGGLE("Distance (m)", g_espShowDistance), /* request: head-label renderer */
    [13] = TOGGLE("Health bar", g_espShowHealth), /* request: stable ped handle and proven health/render path */
    [14] = TOGGLE("Model name", g_espShowModelName), /* request: name resolution and head-label renderer */
    [15] = TOGGLE("Model hash", g_espShowModelHash), /* request: head-label renderer */
    [16] = TOGGLE("Relationship & status", g_espShowStatus), /* request: status interpretation and head-label renderer */
    [17] = TOGGLE("Weapon in hand", g_espShowWeapon), /* request: weapon query/name resolution and head-label renderer */
    [18] = TOGGLE("Vehicle", g_espShowVehicle), /* request: occupied vehicle query/name resolution and head-label renderer */
    [29] = {.type = 3, .label = "Max NPCs drawn", .value = &g_espMaxDrawn, .min = 1, .max = 16, .step = 1},
};

/* v0.6 p33 0xc26e0..0xc28e0. Existing ESP state lives in kEsp. */
static const MenuItem kEspMisc[9] TABLE(kEspMisc) = {
    SUB("View & Camera", CAMERA_VIEW_PAGE),        /* was the placeholder 167, now the camera module */
    SUB("Screen Effects", CAMERA_SCREEN_PAGE),    /* was 168 */
    SUB("Effects Menu", CAMERA_GRADING_PAGE),      /* was 169 */
    SUB("ESP", ESP_MENU_PAGE),
    SUB("ViceOnline Menu", ESP_UNAVAILABLE_PAGE),
    SUB("VI-Patches Menu", OL_PATCHES_PAGE),       /* was the placeholder 170, now the patches module */
    SUB("Mission Replay", OL_PATCHES_MISSION_PAGE),
    SUB("Overlay Menu", OL_PATCHES_OVERLAY_PAGE),
    {.type = 4, .label = "Time while menu is open", .value = &g_espMenuTime, .max = 1, .names = kEspTimeNames},
};

static const MenuItem kEspView[2] TABLE(kEspView) = {
    /* Delegated to kMisc[0] (open p34), not copied. */
    [1] = TITLE("Other camera options are not ported"),
};
static const MenuItem kEspScreen[5] TABLE(kEspScreen) = {
    /* First four rows delegate to kPostFx, in v0.6 p97 order. */
    [4] = TITLE("Night vision options are not ported"),
};
static const MenuItem kEspGrading[] TABLE(kEspGrading) = {TITLE("Grading controls are not ported")};
static const MenuItem kEspUnavailable[] TABLE(kEspUnavailable) = {TITLE("This submenu is not ported")};

#define PAGE(id, name, rows) {(id), (int32_t)(sizeof(rows) / sizeof((rows)[0])), (name), (rows)}
const EspPageRow kEspPages[6] TABLE(kEspPages) = {
    PAGE(ESP_MENU_PAGE, "ESP", kEspV06),
    PAGE(ESP_MISC_PAGE, "Misc Menu", kEspMisc),
    PAGE(ESP_VIEW_PAGE, "View & Camera", kEspView),
    PAGE(ESP_SCREEN_PAGE, "Screen Effects", kEspScreen),
    PAGE(ESP_GRADING_REQUEST_PAGE, "Effects Menu", kEspGrading),
    PAGE(ESP_UNAVAILABLE_PAGE, "Not ported", kEspUnavailable),
};
