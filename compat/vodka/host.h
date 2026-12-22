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
/* Queue a key transition; the top owner's mask is observable, not enforced. */
bool vw_key(DWORD key, WORD repeats, BYTE scan, BOOL extended, BOOL alt, BOOL was, BOOL up);
uint32_t vw_owner_block(void);
/* Owner-only UI fixture: section zero is pause, positive is a settings tab. */
bool vw_open_rows(int section);
bool vw_pick_row(int id);
/* Resolve an inert data token for the test driver. Never a code address. */
void *vw_hook_token(void *target);
#endif
