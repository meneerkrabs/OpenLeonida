/* Host-only 64-bit C view of the prefixes used by PandaMart v7. Not part
 * of the ViceHook SDK or the menu ABI. See docs/VODKA-API.md [23,24,26,27]. */
#ifndef VICEWAVE_GAMEUI_H
#define VICEWAVE_GAMEUI_H
#include "vise.h"

typedef struct {
    uint32_t size;
    int32_t state;
    uint32_t loaded_plugins, failed_plugins;
    uint64_t matched_image_base, tick_count;
    uint32_t luau_watch_active, reserved;
} vise_core_status_info_t;

typedef struct {
    uint32_t size, home_active, home_fill_active, native_overlay_busy;
    uint32_t focused_app_id, focused_app_kind, focused_tile_id;
    int32_t focused_slot;
    uint64_t home_fill_generation, home_clear_generation, home_change_generation;
    uint32_t overlay_token, reserved;
    char overlay_label[64];
} vise_gameui_phone_state_v1;

typedef struct {
    uint32_t size, version, available, reserved;
    void *ctx;
    uintptr_t unused0[15];
    vise_status_t (*phone_app_add)(void *, const char *, const char *, uint64_t, uint32_t *);
    vise_status_t (*phone_app_remove)(void *, uint32_t);
    uintptr_t unused1[16];
    vise_status_t (*picture_load)(void *, const char *, const char *, uint64_t *);
    vise_status_t (*picture_release)(void *, uint64_t);
    uintptr_t unused2[4];
    vise_status_t (*phone_is_open)(void *, int32_t *);
    uintptr_t unused3[5];
    vise_status_t (*phone_app_poll)(void *, uint32_t, uint32_t *);
    uintptr_t unused4[25];
    vise_status_t (*picture_rgba)(void *, const char *, uint32_t, uint32_t,
                                  const uint8_t *, size_t, uint64_t *);
    uintptr_t unused5[4];
    vise_status_t (*phone_screen_state)(void *, vise_gameui_phone_state_v1 *);
    vise_status_t (*phone_overlay_set)(void *, uint32_t, int32_t, const char *);
} VwGameUi;

int vise_core_get_status(vise_core_status_info_t *out);
int vise_core_get_gameui_api(void *out, uint32_t size);
#endif
