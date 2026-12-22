#ifndef VICEWAVE_VODKA_HOST_H
#define VICEWAVE_VODKA_HOST_H
#include "vicehook.h"
#include "../../LeonidaMenu/src/natives.h"

/* Host-only driver, NOT exports of VODKA or ViceHook. Single owner thread,
 * cooperative scripts. All borrowed storage must outlive vw_detach(). */
#define VW_SCRIPT_LIMIT 8
/* PandaMart v7: inspect ONE candidate's names; do not load or call it. */
typedef enum { VW_INCOMPLETE, VW_VISE_BRIDGE, VW_STANDALONE } VwCandidate;
VwCandidate vw_classify_vicehook(const char *const *names, size_t count);

typedef struct {
    uint64_t id;
    void (*handler)(NativeCtx *);
} VwNative;

typedef struct {
    const VwNative *table; /* Strictly ascending mapped IDs, local mocks only. */
    size_t count;
    void *arena; /* The only permitted target of memRead/memWrite. */
    size_t bytes;
    void (*log)(const char *);
    const char *storage_dir; /* Optional trusted, dedicated owner-only directory. */
} VwHost;

typedef BOOL (*VwEntry)(HMODULE, DWORD, void *);
bool vw_attach(const VwHost *host, HMODULE module, VwEntry entry, void (*on_load)(void));
/* Owner only. Run at most one slice per eligible script; false if idle.
 * Supply increasing frame numbers and monotonic milliseconds. vw_tick
 * auto-advances the frame when the driver has only a clock. */
bool vw_script_tick(uint64_t frame, uint64_t now_ms);
bool vw_tick(uint64_t now_ms);
void vw_detach(void);
/* Optional single tick source. The VISE API and clock outlive detach. */
struct vise_host_api_v1;
typedef struct { uint64_t frame, now_ms; } VwClock;
bool vw_bind_vise(const struct vise_host_api_v1 *api, const VwClock *clock);
/* Inject a host snapshot between slices. A closed -> open edge rebuilds tiles. */
bool vw_set_input(bool open, uint32_t focus, const VhPad *pad, int kind);
bool vw_tile_icon(uint32_t id, uint64_t *icon);
bool vw_phone_launch(uint32_t id);
bool vw_picture_pixel(uint64_t key, uint32_t x, uint32_t y, uint8_t out[4]);
/* Queue a transition. The top mask affects only the offline game view. */
bool vw_key(DWORD key, WORD repeats, BYTE scan, BOOL extended, BOOL alt, BOOL was, BOOL up);
uint32_t vw_owner_block(void);
/* Owner-only UI fixture: section zero is pause, positive is a settings tab. */
bool vw_open_rows(int section);
bool vw_pick_row(int id);
/* Resolve an inert data token for the test driver. Never a code address. */
void *vw_hook_token(void *target);
/* Driver copies snapshots. Threads newest first; messages oldest first.
 * sim_mask bit i selects sims[i]. The host derives totals and newest IDs. */
typedef struct { uint32_t id, flags; } VwStockTile;
typedef struct {
    unsigned sim_count, contact_count, thread_count, message_count;
    VhPhoneSim sims[8];
    VhPhoneContact contacts[64];
    struct { uint32_t id, sim_mask; } threads[64];
    struct { uint32_t thread, key; int flags; } messages[256];
} VwPhoneBook;
bool vw_phone_book(const VwPhoneBook *book);
bool vw_stock_home(const VwStockTile *tiles, unsigned count);
/* Headless UI readback and input. Timing uses accepted ticks only. */
enum { VW_HINT = 7, VW_SUBTITLE = 12, VW_PROMPT = 13 };
typedef struct {
    int kind;
    uint32_t action;
    char title[256], text[512];
} VwHudItem;
bool vw_hud_item(int id, VwHudItem *out);
bool vw_hint_status(int id, int status);
bool vw_prompt_press(uint32_t action);
bool vw_stock_objective(const char *text);
bool vw_stock_label(uint32_t label, const char *text);
typedef struct { char heading[128], body[4096], buttons[256]; } VwAlert;
bool vw_alert_read(int id, VwAlert *out);
bool vw_alert_press(int id, int button);
/* Map source and readback. A null position retires an entity. Texture
 * values name inert driver assets, not image addresses or game keys. */
typedef struct {
    Vector3 pos;
    Entity follow;
    uint32_t label, colour;
    VhMarkerInfo info;
} VwMarker;
bool vw_entity_position(Entity entity, const Vector3 *pos);
bool vw_read_marker(int id, VwMarker *out);
bool vw_texture(const char *dictionary, const char *texture, uint64_t value);
uint64_t vw_sprite_value(uint32_t sprite);
/* Last committed game-side view. SDK reads always see raw input. */
typedef struct {
    bool down[256], console;
    VhPad pad;
    VhMouse mouse;
} VwGameInput;
bool vw_game_input(VwGameInput *out);
bool vw_set_mouse(const VhMouse *mouse);
enum { VW_SHIFT = 1, VW_CTRL = 2, VW_ALT = 4 };
bool vw_layout(unsigned vk, unsigned modifiers, const char *text);
/* Start a synthetic world with one stock player. Destroyed on reload. */
bool vw_world_start(Ped player);
bool vw_retire(Entity entity);
typedef struct { bool siren; float gas, brake; } VwControls;
bool vw_controls(Vehicle v, VwControls *out);
typedef struct { bool rotated, transformed; Vector3 rotation, offset, scale; } VwPose;
bool vw_pose(Ped ped, int bone, VwPose *out);
bool vw_modifier(uint32_t *key, float *strength);
/* Metadata describes the synthetic host, never an actual PE or title. */
typedef struct {
    uint32_t timestamp, version;
    const char *game, *build, *layer, *log_path, *plugin, *needs;
    bool foreground, unobscured;
} VwProfile;
bool vw_profile(const VwProfile *profile);
bool vw_update_source(const VhUpdate *rows, int count);
/* Fictional story only. No calls to the native adapter, VM or game filesystem. */
typedef struct {
    VhFlow flow;
    uint32_t nodes[16];
    int64_t balances[4];
    bool checking;
    struct { uint32_t thread, program; uint64_t cells[16]; } scripts[8];
    int count;
} VwStory;
bool vw_story(const VwStory *snapshot);
/* Queue a fictional thread identity query, never a game or plugin call. */
bool vw_story_identity(uint32_t thread);
bool vw_save_request(uint32_t bits);
uint32_t vw_saved(void);
/* 64x64 headless surfaces, premultiplied RGBA. */
bool vw_pixel(bool phone, unsigned x, unsigned y, uint32_t *rgba);
bool vw_background(const uint32_t *pixels);
/* Queue one synthetic presentation for the next frame commit. No GPU objects. */
bool vw_queue_present(void);
/* Named, copied mono 1 kHz PCM fixtures. No filesystem or device. */
bool vw_pcm(const wchar_t *path, const int16_t *samples, int count);
bool vw_listener(Vector3 pos, bool radio_on);
bool vw_mix(int16_t *sample, uint64_t *icon);
/* Inert store reads and mod manifests, not OS paths or archive data. */
bool vw_store_read(const char *store, uint64_t offset, uint32_t stored, void *out, uint32_t size);
bool vw_manifest(const char *path, const char *name, const VhStreamFile *stream);
#endif
