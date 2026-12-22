#include "gameui.h"
#include "host.h"
#include "internal.h"
#include "storage.h"
#include <png.h>
#include <stdlib.h>
#include <string.h>

/* Opaque host keys: never game dictionary hashes or pointers. */
#define PICTURE_BASE UINT64_C(0x5657494300000000)
enum { PICTURE_LIMIT = 16, ICON_AXIS = 512 };
typedef struct {
    uint64_t key;
    char name[101];
    uint32_t width, height;
    uint8_t *pixels;
} Picture;

enum { APP_LIMIT = 32 };
typedef struct {
    uint32_t id, launches;
    uint64_t icon;
    char name[101], label[101];
} App;

/* A cookie is compared, never dereferenced. Reusing the address of a
 * singleton here would let an old table mutate the next session. */
static struct {
    void *cookie;
    uint64_t ticks;
    App apps[APP_LIMIT];
    Picture pictures[PICTURE_LIMIT];
    vise_gameui_phone_state_v1 home;
} ui;

void vw_gameui_reset(void)
{
    for (unsigned i = 0; i < PICTURE_LIMIT; ++i) free(ui.pictures[i].pixels);
    memset(&ui, 0, sizeof ui);
}

bool vw_gameui_start(void)
{
    ui.home.focused_slot = -1;
    ui.cookie = (void *)(uintptr_t)vw_next_id();
    return ui.cookie != NULL;
}

void vw_gameui_tick(void)
{
    if (ui.ticks != UINT64_MAX) ++ui.ticks;
}

int vise_core_get_status(vise_core_status_info_t *out)
{
    if (!out || out->size < 24) return 0;
    vise_core_status_info_t status = {0};
    status.size = out->size < sizeof status ? out->size : sizeof status;
    if (vw_participant() && ui.cookie) {
        status.state = 2;
        status.loaded_plugins = 1;
        status.tick_count = ui.ticks;
    }
    memcpy(out, &status, status.size);
    return 1;
}

static bool session(void *ctx)
{
    return vw_participant() && ctx && ctx == ui.cookie;
}

static App *app_by_id(uint32_t id)
{
    if (id) for (unsigned i = 0; i < APP_LIMIT; ++i)
        if (ui.apps[i].id == id) return &ui.apps[i];
    return NULL;
}

bool vw_gameui_app(uint32_t id)
{
    return app_by_id(id) != NULL;
}

bool vw_gameui_icon(uint32_t id, uint64_t *icon)
{
    App *app = app_by_id(id);
    if (!app) return false;
    *icon = app->icon;
    return true;
}

uint32_t vw_gameui_focus(void)
{
    return ui.home.focused_tile_id;
}

/* The injected home build is synchronous. Keep raw focus separate from
 * the temporary overlay so releasing it restores the underlying tile. */
void vw_gameui_home(bool open, uint32_t focus, int slot)
{
    vise_gameui_phone_state_v1 *h = &ui.home;
    if (open != h->home_active) {
        if (open) ++h->home_fill_generation;
        else ++h->home_clear_generation;
        ++h->home_change_generation;
        h->home_active = open;
        h->overlay_token = 0;
        memset(h->overlay_label, 0, sizeof h->overlay_label);
        for (unsigned i = 0; i < APP_LIMIT; ++i) ui.apps[i].launches = 0;
    }
    App *app = open ? app_by_id(focus) : NULL;
    if (app) slot = (int)(app - ui.apps);
    if (!open || slot < 0) focus = 0;
    if (focus != h->focused_tile_id || slot != h->focused_slot) ++h->home_change_generation;
    h->focused_app_id = h->focused_tile_id = focus;
    h->focused_slot = focus ? slot : -1;
    h->focused_app_kind = !focus ? 0 : app ? 1 : 3;
}

bool vw_phone_launch(uint32_t id)
{
    if (!vw_idle_driver() || !ui.home.home_active || ui.home.overlay_token ||
        id != ui.home.focused_tile_id) return false;
    App *app = app_by_id(id);
    if (!app || app->launches == UINT32_MAX) return false;
    ++app->launches;
    return true;
}

static Picture *picture(uint64_t key)
{
    if (key) for (unsigned i = 0; i < PICTURE_LIMIT; ++i)
        if (ui.pictures[i].key == key) return &ui.pictures[i];
    return NULL;
}

bool vw_picture_pixel(uint64_t key, uint32_t x, uint32_t y, uint8_t out[4])
{
    Picture *p = vw_idle_driver() ? picture(key) : NULL;
    if (!p || !out || x >= p->width || y >= p->height) return false;
    memcpy(out, p->pixels + 4 * (y * p->width + x), 4);
    return true;
}

static vise_status_t release_picture(void *ctx, uint64_t key)
{
    if (!session(ctx) || !vw_in_script()) return VISE_ERR_UNAVAILABLE;
    Picture *p = picture(key);
    if (!p) return VISE_ERR_NOT_FOUND;
    for (unsigned i = 0; i < APP_LIMIT; ++i)
        if (ui.apps[i].icon == key) return VISE_ERR_UNAVAILABLE;
    free(p->pixels);
    *p = (Picture){0};
    return VISE_OK;
}

static vise_status_t store(const char *name, uint32_t w, uint32_t h,
                           const uint8_t *data, size_t length, uint64_t *out, bool replace)
{
    if (!vw_text(name, 100, true) || !*name || !data || !w || !h ||
        w > ICON_AXIS || h > ICON_AXIS || length != 4 * w * h) return VISE_ERR_INVALID_ARG;
    Picture *slot = NULL;
    for (unsigned i = 0; i < PICTURE_LIMIT; ++i) {
        Picture *p = &ui.pictures[i];
        if (!p->key && !slot) slot = p;
        if (p->key && !strcmp(p->name, name)) {
            if (!replace) return VISE_ERR_ALREADY_REGISTERED;
            slot = p;
            break;
        }
    }
    if (!slot) return VISE_ERR_OUT_OF_MEMORY;
    uint8_t *pixels = malloc(length);
    if (!pixels) return VISE_ERR_OUT_OF_MEMORY;
    if (!slot->key) {
        int id = vw_next_id();
        if (!id) { free(pixels); return VISE_ERR_OUT_OF_MEMORY; }
        slot->key = PICTURE_BASE | (uint32_t)id;
    }
    memcpy(pixels, data, length);
    free(slot->pixels);
    slot->pixels = pixels;
    slot->width = w;
    slot->height = h;
    strcpy(slot->name, name);
    *out = slot->key;
    return VISE_OK;
}

static vise_status_t upload(void *ctx, const char *name, uint32_t w, uint32_t h,
                            const uint8_t *data, size_t length, uint64_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    if (!session(ctx) || !vw_in_script()) return VISE_ERR_UNAVAILABLE;
    return store(name, w, h, data, length, out, true);
}

static vise_status_t load_png(void *ctx, const char *path, const char *name, uint64_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    if (!session(ctx) || !vw_in_script()) return VISE_ERR_UNAVAILABLE;
    if (!vw_text(path, 63, true)) return VISE_ERR_INVALID_ARG;
    const char *ext = strrchr(path, '.');
    if (!ext || ext == path || strcmp(ext, ".png")) return VISE_ERR_INVALID_ARG;
    char stem[64];
    vw_copy_text(stem, (int)(ext - path) + 1, path);
    if (!name || !*name) name = stem;
    uint8_t *file = malloc(VW_FILE_LIMIT);
    if (!file) return VISE_ERR_OUT_OF_MEMORY;
    size_t bytes;
    png_image img = {.version = PNG_IMAGE_VERSION};
    vise_status_t status = VISE_ERR_INVALID_ARG;
    if (vw_file_read(path, file, VW_FILE_LIMIT, &bytes) &&
        png_image_begin_read_from_memory(&img, file, bytes) &&
        img.width <= ICON_AXIS && img.height <= ICON_AXIS) {
        img.format = PNG_FORMAT_RGBA;
        size_t length = PNG_IMAGE_SIZE(img);
        uint8_t *raw = malloc(length);
        if (!raw) status = VISE_ERR_OUT_OF_MEMORY;
        else if (png_image_finish_read(&img, NULL, raw, 0, NULL))
            status = store(name, img.width, img.height, raw, length, out, false);
        free(raw);
    }
    png_image_free(&img);
    free(file);
    return status;
}

static vise_status_t app_add(void *ctx, const char *name, const char *label,
                             uint64_t icon, uint32_t *out)
{
    static uint32_t next = 0x4c415001u;
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    if (!session(ctx) || !vw_in_script()) return VISE_ERR_UNAVAILABLE;
    if (!label || !*label) label = name;
    if (!icon || !vw_text(name, 100, true) || !*name || !vw_text(label, 100, true))
        return VISE_ERR_INVALID_ARG;
    if ((icon >> 32) == (PICTURE_BASE >> 32) && !picture(icon)) return VISE_ERR_NOT_FOUND;
    App *slot = NULL;
    for (unsigned i = 0; i < APP_LIMIT; ++i) {
        App *a = &ui.apps[i];
        if (!a->id && !slot) slot = a;
        if (a->id && !strcmp(name, a->name)) { slot = a; break; }
    }
    if (!slot) return VISE_ERR_OUT_OF_MEMORY;
    if (!slot->id) {
        while (next < UINT32_MAX && (phoneAppShown(next) >= 0 || vw_stock_slot(next) >= 0)) ++next;
        if (next == UINT32_MAX) return VISE_ERR_OUT_OF_MEMORY;
        slot->id = next++;
    }
    strcpy(slot->name, name);
    strcpy(slot->label, label);
    slot->icon = icon;
    *out = slot->id;
    return ui.home.home_active ? VISE_OK : VISE_ERR_UNAVAILABLE;
}

static vise_status_t overlay(void *ctx, uint32_t token, int32_t active, const char *label)
{
    if (!session(ctx)) return VISE_ERR_UNAVAILABLE;
    vise_gameui_phone_state_v1 *h = &ui.home;
    if (!label || !active) label = "";
    if (active) {
        if (!token || !vw_text(label, 63, true)) return VISE_ERR_INVALID_ARG;
        if (!h->home_active) return VISE_ERR_UNAVAILABLE;
    } else {
        if (token && h->overlay_token && token != h->overlay_token) return VISE_ERR_NOT_FOUND;
        token = 0;
    }
    if (h->overlay_token != token || strcmp(label, h->overlay_label)) {
        h->overlay_token = token;
        memset(h->overlay_label, 0, sizeof h->overlay_label);
        strcpy(h->overlay_label, label);
        ++h->home_change_generation;
    }
    return VISE_OK;
}

static vise_status_t app_remove(void *ctx, uint32_t id)
{
    if (!session(ctx) || !vw_in_script()) return VISE_ERR_UNAVAILABLE;
    App *app = app_by_id(id);
    if (!app) return VISE_ERR_NOT_FOUND;
    if (ui.home.overlay_token == id) overlay(ctx, id, 0, NULL);
    if (ui.home.focused_tile_id == id) vw_gameui_home(true, 0, -1);
    *app = (App){0};
    return VISE_OK;
}

static vise_status_t is_open(void *ctx, int32_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    if (!session(ctx)) return VISE_ERR_UNAVAILABLE;
    *out = ui.home.home_active;
    return VISE_OK;
}

static vise_status_t poll_app(void *ctx, uint32_t id, uint32_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    if (!session(ctx)) return VISE_ERR_UNAVAILABLE;
    if (!id) return VISE_ERR_INVALID_ARG;
    App *app = app_by_id(id);
    if (!app) return VISE_ERR_NOT_FOUND;
    if (app->launches) {
        --app->launches;
        *out = id;
    }
    return VISE_OK;
}

static vise_status_t screen_state(void *ctx, vise_gameui_phone_state_v1 *out)
{
    if (!out || out->size < sizeof *out) return VISE_ERR_INVALID_ARG;
    if (!session(ctx)) return VISE_ERR_UNAVAILABLE;
    *out = ui.home;
    out->size = sizeof *out;
    if (out->overlay_token) {
        out->native_overlay_busy = 1;
        out->focused_app_kind = 2;
        out->focused_app_id = out->overlay_token;
    }
    return VISE_OK;
}

int vise_core_get_gameui_api(void *out, uint32_t size)
{
    if (!vw_participant() || !ui.cookie || !out || size < sizeof(uint32_t)) return 0;
    VwGameUi api = {
        .size = size < sizeof api ? size : sizeof api,
        .version = 1, .available = 1, .ctx = ui.cookie,
        .phone_app_add = app_add, .phone_app_remove = app_remove,
        .phone_is_open = is_open, .phone_app_poll = poll_app,
        .picture_load = load_png, .picture_rgba = upload, .picture_release = release_picture,
        .phone_screen_state = screen_state, .phone_overlay_set = overlay,
    };
    memcpy(out, &api, api.size);
    return 1;
}
