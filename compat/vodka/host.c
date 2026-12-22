/* Offline only. Workers preserve C stacks across WAIT. Only the attaching
 * thread ever calls the menu adapter; it dispatches local test handlers. */
#include "host.h"
#include "internal.h"
#include "../../tools/romp/sdk-integratie/vendor/VISE/sdk/include/vise.h"
#include "../../tools/romp/sdk-integratie/include/ol_action_native.h"
#include "world.h"
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

/* All participants take turns. The mutex publishes ownership on each
 * transition; no mod callback or native runs with the mutex held. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static atomic_flag occupied = ATOMIC_FLAG_INIT;
static _Thread_local bool driver;

typedef struct {
    uintptr_t handler;
    int count;
    bool ok;
    uint64_t args[OL_NATIVE_MAX_SLOTS], result[16];
} Call;

typedef struct {
    void (*fn)(void);
    pthread_t thread;
    uint32_t id;
    bool started, ready;
    enum { PARKED, RUNNING, REQUEST, STOP } state;
    uint64_t yielded;
    DWORD delay;
    Call call, *pending;
} Script;

enum { HOOK_LIMIT = 16, UNLOAD_LIMIT = 64 };
typedef struct {
    int id;
    void *target, *token;
} Hook;

static int last_hook_id; /* don't recycle stale IDs across attachments */
static _Thread_local Script *current;
static _Thread_local Call *staging;
static struct {
    const VwHost *host;
    const vise_host_api_v1 *vise;
    const VwClock *clock;
    vise_handle_t tick;
    HMODULE module;
    VwEntry entry;
    void (*on_load)(void);
    void (*cleanup[UNLOAD_LIMIT])(void);
    unsigned cleanups;
    bool reload, transitioning;
    int root;
    Hook hooks[HOOK_LIMIT];
    Script scripts[VW_SCRIPT_LIMIT];
    bool busy, has_frame, discovered, palette;
    uint64_t frame, now;
} mod;

uint32_t vw_fiber(void)
{
    return current && staging == &current->call ? current->id : 0;
}

uint64_t vw_now(void)
{
    return vw_participant() ? mod.now : 0;
}

bool vw_in_script(void)
{
    return staging != NULL;
}

bool vw_idle_driver(void)
{
    return driver && !mod.busy;
}

bool vw_participant(void)
{
    return driver || current;
}

bool vw_owns(void *module)
{
    return vw_participant() && module == mod.module;
}

/* A callback gets isolated native staging, even inside a script. Only the
 * original worker frame can yield. Driver callbacks already own dispatch. */
void vw_as_script(void (*fn)(void *), void *ctx)
{
    Call local = {0}, *saved = staging;
    staging = &local;
    fn(ctx);
    staging = saved;
}

void scriptRegister(HMODULE module, void (*fn)(void))
{
    if (!vw_participant() || module != mod.module || !fn) return;
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        if (!s->fn && !s->started) {
            s->id = (uint32_t)vw_next_id();
            s->fn = fn;
            s->ready = false; /* registrations during a slice wait for the next tick */
            return;
        }
    }
}

void scriptRegisterAdditionalThread(HMODULE module, void (*fn)(void))
{
    scriptRegister(module, fn);
}

void scriptUnregister(HMODULE module)
{
    if (!vw_participant() || module != mod.module) return;
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) mod.scripts[i].fn = NULL;
}

static void *run_script(void *arg)
{
    current = arg;
    staging = &current->call;
    current->fn();
    layerEnd();
    pthread_mutex_lock(&lock);
    current->fn = NULL;
    current->state = STOP;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    return NULL;
}

void scriptWait(DWORD ms)
{
    if (!current || staging != &current->call) return;
    layerEnd();
    pthread_mutex_lock(&lock);
    current->call.handler = 0;
    current->yielded = mod.now;
    current->delay = ms;
    current->state = PARKED;
    pthread_cond_broadcast(&changed);
    while (current->state == PARKED) pthread_cond_wait(&changed, &lock);
    bool stop = current->state == STOP;
    pthread_mutex_unlock(&lock);
    if (stop) pthread_exit(NULL);
}

static void reap(void)
{
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        if (!s->started || s->fn) continue;
        pthread_mutex_lock(&lock);
        s->state = STOP;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
        pthread_join(s->thread, NULL);
        *s = (Script){0};
    }
}

static void dispatch(Call *call)
{
    uintptr_t handler = call->handler;
    call->handler = 0;
    memset(call->result, 0, sizeof call->result);
    call->ok = ol_action_native(handler, call->args, call->count, call->result) != 0;
}

static bool resume(Script *s)
{
    pthread_mutex_lock(&lock);
    s->state = RUNNING;
    if (!s->started) {
        s->started = true;
        if (pthread_create(&s->thread, NULL, run_script, s)) {
            s->started = false;
            s->state = PARKED;
            pthread_mutex_unlock(&lock);
            return false;
        }
    } else {
        pthread_cond_broadcast(&changed);
    }
    for (;;) {
        while (s->state == RUNNING) pthread_cond_wait(&changed, &lock);
        if (s->state != REQUEST) break;
        pthread_mutex_unlock(&lock);
        dispatch(s->pending);
        pthread_mutex_lock(&lock);
        s->state = RUNNING;
        pthread_cond_broadcast(&changed);
    }
    pthread_mutex_unlock(&lock);
    return true;
}

/* Intersect the driver's bindings with the repository's mapped IDs once.
 * Nothing in the generated projection is ever cast to a function pointer. */
static bool valid_table(const VwHost *host)
{
    const uint64_t *ids = vw_mapped_ids;
    const size_t count = vw_mapped_count;
    if (host->count > count || (!host->table && host->count)) return false;
    size_t j = 0;
    for (size_t i = 0; i < host->count; ++i) {
        const VwNative *row = &host->table[i];
        while (j < count && ids[j] < row->id) ++j;
        if (j == count || ids[j] != row->id || !row->handler) return false;
        ++j;
    }
    return true;
}

int vw_storage_root(void)
{
    return vw_participant() ? mod.root : -1;
}

static void clear_callbacks(void)
{
    vw_events_reset(false);
    vw_input_reset();
    vw_gameui_reset();
    vw_rows_reset();
    vw_menu_reset();
    vw_claims_reset();
    vw_capture_reset();
    vw_map_reset();
    vw_alerts_reset();
    vw_world_reset();
    vw_profile_reset();
    vw_story_reset();
    vw_canvas_reset();
    vw_images_reset();
    vw_type_reset();
    vw_sound_reset();
    vw_assets_reset();
    vw_hud_reset();
    mod.cleanups = 0;
    memset(mod.cleanup, 0, sizeof mod.cleanup);
    memset(mod.hooks, 0, sizeof mod.hooks);
}

static void reset(void)
{
    if (mod.vise) mod.vise->unregister_tick(mod.vise->ctx, mod.tick);
    clear_callbacks();
    if (mod.root >= 0) close(mod.root);
    memset(&mod, 0, sizeof mod);
    driver = false;
    atomic_flag_clear(&occupied);
}

static bool load(void)
{
    if (!vw_gameui_start()) return false;
    vw_events_reset(true);
    mod.transitioning = true;
    if (mod.entry && !mod.entry(mod.module, DLL_PROCESS_ATTACH, NULL)) return false;
    if (mod.on_load) mod.on_load();
    mod.transitioning = false;
    return true;
}

bool vw_attach(const VwHost *host, HMODULE module, VwEntry entry, void (*on_load)(void))
{
    if (!module || !host || (!entry && !on_load) || !valid_table(host) ||
        (!host->arena && host->bytes) || host->bytes > UINTPTR_MAX - (uintptr_t)host->arena ||
        atomic_flag_test_and_set(&occupied)) return false;
    driver = true;
    mod.host = host;
    mod.module = module;
    mod.entry = entry;
    mod.on_load = on_load;
    vw_profile_reset();
    mod.busy = true;
    mod.root = host->storage_dir ? vw_private_dir(host->storage_dir) : -1;
    vw_shortcuts_start();
    if ((host->storage_dir && mod.root < 0) || !load()) {
        reset();
        return false;
    }
    mod.busy = false;
    return true;
}

void unloadHandlerRegister(HMODULE module, void (*handler)(void))
{
    if (vw_owns(module) && handler && mod.cleanups < UNLOAD_LIMIT)
        mod.cleanup[mod.cleanups++] = handler;
}

void requestPluginReload(void)
{
    if (vw_participant() && !mod.transitioning) mod.reload = true;
}

void pluginsReload(void)
{
    requestPluginReload();
}

static void cleanup(void *slot)
{
    void (**handler)(void) = slot;
    (*handler)();
}

static void unload(bool reload)
{
    mod.transitioning = true;
    mod.reload = false;
    if (reload) {
        unsigned count = mod.cleanups;
        for (unsigned i = 0; i < count; ++i) vw_as_script(cleanup, &mod.cleanup[i]);
    }
    scriptUnregister(mod.module);
    reap();
    if (mod.entry) mod.entry(mod.module, DLL_PROCESS_DETACH, NULL);
}

static bool drive(uint64_t frame, uint64_t now_ms)
{
    if (!driver || mod.busy || (mod.has_frame && frame <= mod.frame) || now_ms < mod.now)
        return false;
    mod.busy = mod.has_frame = true;
    mod.frame = frame;
    mod.now = now_ms;
    vw_gameui_tick();
    vw_looks_tick();
    vw_map_tick();
    vw_profile_tick(now_ms);
    vw_canvas_tick(now_ms);
    vw_images_tick(now_ms);
    vw_type_tick(now_ms);
    vw_sound_tick(now_ms);
    vw_assets_tick(now_ms);
    vw_hud_tick(now_ms);
    reap();
    bool ran = false;
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        s->ready = s->fn && now_ms - s->yielded >= s->delay;
    }
    ran |= vw_events_tick();
    ran |= vw_input_tick();
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        if (s->ready && s->fn) ran |= resume(s);
    }
    vw_profile_commit();
    vw_story_commit();
    vw_type_commit();
    vw_canvas_commit();
    vw_input_commit();
    if (mod.reload) {
        unload(true);
        clear_callbacks();
        memset(mod.scripts, 0, sizeof mod.scripts);
        if (!load()) {
            reset();
            return false;
        }
        ran = true;
    } else {
        reap();
    }
    mod.busy = false;
    return ran;
}

static void VISE_CALL vise_tick(void *user, double dt_seconds)
{
    /* Don't integrate a float delta: use the same frame and clock gates as
     * the manual driver, including repeated frames and backwards time. */
    (void)dt_seconds;
    if (vw_idle_driver() && mod.vise == user && mod.clock)
        drive(mod.clock->frame, mod.clock->now_ms);
}

bool vw_bind_vise(const vise_host_api_v1 *api, const VwClock *clock)
{
    if (!vw_idle_driver() || mod.vise || !clock || !vise_host_compatible(api) ||
        !api->ctx || !api->register_tick || !api->unregister_tick) return false;
    vise_handle_t handle = {0};
    mod.busy = true;
    vise_status_t status = api->register_tick(api->ctx, vise_tick, (void *)api, &handle);
    mod.busy = false;
    if (status != VISE_OK || !vise_handle_valid(handle)) return false;
    mod.tick = handle;
    mod.clock = clock;
    mod.vise = api;
    return true;
}

bool vw_script_tick(uint64_t frame, uint64_t now_ms)
{
    return driver && !mod.vise && drive(frame, now_ms);
}

bool vw_tick(uint64_t now_ms)
{
    return driver && vw_script_tick(mod.has_frame ? mod.frame + 1 : 0, now_ms);
}

bool vw_pick_row(int id)
{
    if (!vw_idle_driver()) return false;
    mod.busy = true;
    bool picked = vw_rows_pick(id);
    mod.busy = false;
    return picked;
}

void vw_detach(void)
{
    if (!driver || mod.busy) return;
    mod.busy = true;
    unload(false);
    reset();
}

static uintptr_t lookup(uint64_t id)
{
    if (!vw_participant() || !id) return 0;
    size_t lo = 0, hi = mod.host->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const VwNative *row = &mod.host->table[mid];
        if (row->id == id) return (uintptr_t)row->handler;
        if (row->id < id) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

int getNativeCount(void)
{
    return vw_participant() ? (int)mod.host->count : 0;
}

BOOL nativeExists(uint64_t id)
{
    return lookup(id) != 0;
}

void nativeInit(uint64_t id)
{
    if (!staging) return;
    staging->handler = lookup(id);
    staging->count = 0;
    memset(staging->args, 0, sizeof staging->args);
}

void nativePush64(uint64_t cell)
{
    Call *call = staging;
    if (!call || !call->handler) return;
    if (call->count == OL_NATIVE_MAX_SLOTS) call->handler = 0; /* poison, don't truncate */
    else call->args[call->count++] = cell;
}

uint64_t *nativeCall(void)
{
    Call *call = staging;
    if (!call || !call->handler) return NULL;
    if (driver) {
        staging = NULL;
        dispatch(call);
        staging = call;
        return call->ok ? call->result : NULL;
    }
    pthread_mutex_lock(&lock);
    current->pending = call;
    current->state = REQUEST;
    pthread_cond_broadcast(&changed);
    while (current->state == REQUEST) pthread_cond_wait(&changed, &lock);
    current->pending = NULL;
    pthread_mutex_unlock(&lock);
    return call->ok ? call->result : NULL;
}

static bool in_arena(const void *p, size_t n)
{
    if (!vw_participant() || !p || !n || n > mod.host->bytes || n > 64u * 1024u * 1024u) return false;
    uintptr_t base = (uintptr_t)mod.host->arena;
    return (uintptr_t)p >= base && (uintptr_t)p - base <= mod.host->bytes - n;
}

BOOL memRead(const void *address, void *out, size_t size)
{
    if (!out || !in_arena(address, size)) return FALSE;
    memmove(out, address, size);
    return TRUE;
}

BOOL memWrite(void *address, const void *in, size_t size)
{
    if (!in || !in_arena(address, size)) return FALSE;
    memmove(address, in, size);
    return TRUE;
}

/* Optional, driver-owned VWF1 color table. Never accept a replacement
 * pointer or change the address range already approved by vw_attach. */
bool vw_has_arena(void)
{
    return vw_participant() && mod.host->bytes;
}

bool vw_palette_pending(void)
{
    return vw_has_arena() && !mod.discovered && !mod.has_frame;
}

bool vw_palette_ready(void)
{
    return vw_participant() && mod.palette;
}

BOOL gameImageSet(void *base, uint64_t size)
{
    if (!vw_palette_pending() || base != mod.host->arena || size != mod.host->bytes ||
        size < 9 || size > 4 + 32 * 5 || (size - 4) % 5 || memcmp(base, "VWF1", 4)) return FALSE;
    mod.palette = mod.discovered = true;
    return TRUE;
}

void *getGameImage(size_t *size)
{
    if (vw_participant()) mod.discovered = true;
    size_t bytes = vw_participant() ? mod.host->bytes : 0;
    if (size) *size = bytes;
    return bytes ? mod.host->arena : NULL;
}

void *getGameBase(void)
{
    return getGameImage(NULL);
}

/* The only hookable objects are inert bytes in the fixture arena. This is
 * a one-hop routing table for tests, not a detour or a pointer to code. */
void *vw_hook_token(void *target)
{
    if (!driver || !in_arena(target, 1)) return NULL;
    for (unsigned i = 0; i < HOOK_LIMIT; ++i)
        if (mod.hooks[i].target == target) return mod.hooks[i].token;
    return target;
}

int hookInstall(HMODULE module, void *target, void *detour, void **original,
                const void *expected, int expectedSize)
{
    if (!vw_participant() || module != mod.module || !original || target == detour ||
        !in_arena(target, 1) || !in_arena(detour, 1) || last_hook_id == INT_MAX ||
        expectedSize < 0 || expectedSize > 64 || (!!expected != !!expectedSize)) return 0;
    if (expected && (!in_arena(target, (size_t)expectedSize) ||
                     memcmp(target, expected, (size_t)expectedSize))) return 0;
    Hook *slot = NULL;
    for (unsigned i = 0; i < HOOK_LIMIT; ++i) {
        if (mod.hooks[i].target == target) return 0;
        if (!mod.hooks[i].id) slot = &mod.hooks[i];
    }
    if (!slot) return 0;
    *slot = (Hook){++last_hook_id, target, detour};
    *original = target;
    return slot->id;
}

BOOL hookRemove(int id)
{
    if (!vw_participant() || id <= 0) return FALSE;
    for (unsigned i = 0; i < HOOK_LIMIT; ++i) {
        if (mod.hooks[i].id != id) continue;
        mod.hooks[i] = (Hook){0};
        return TRUE;
    }
    return FALSE;
}

void logLine(const char *msg)
{
    if (msg && vw_participant() && mod.host->log) mod.host->log(msg);
}

VwCandidate vw_classify_vicehook(const char *const *names, size_t count)
{
    static const char *const required[] = {"scriptRegister", "scriptWait", "nativeInit", "nativeCall"};
    enum { NAMES = sizeof required / sizeof *required };
    unsigned mask = 0;
    if (!names) return VW_INCOMPLETE;
    for (size_t i = 0; i < count; ++i) {
        if (!names[i]) continue;
        if (!strcmp(names[i], "vise_compat_vicehook_init")) return VW_VISE_BRIDGE;
        for (unsigned j = 0; j < NAMES; ++j)
            if (!strcmp(names[i], required[j])) mask |= 1u << j;
    }
    return mask == (1u << NAMES) - 1 ? VW_STANDALONE : VW_INCOMPLETE;
}
