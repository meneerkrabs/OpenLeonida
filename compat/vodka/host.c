/* Offline only. Workers preserve C stacks across WAIT. Only the attaching
 * thread ever calls the menu adapter; it dispatches local test handlers. */
#include "host.h"
#include "internal.h"
#include "../../tools/romp/sdk-integratie/include/ol_action_native.h"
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
    uint64_t args[8], result[16];
} Call;

typedef struct {
    void (*fn)(void);
    pthread_t thread;
    bool started, ready;
    enum { PARKED, RUNNING, REQUEST, STOP } state;
    uint64_t yielded;
    DWORD delay;
    Call call;
} Script;

enum { HOOK_LIMIT = 16 };
typedef struct {
    int id;
    void *target, *token;
} Hook;

static int last_hook_id; /* don't recycle stale IDs across attachments */
static _Thread_local Script *current;
static struct {
    const VwHost *host;
    HMODULE module;
    VwEntry entry;
    int root;
    Hook hooks[HOOK_LIMIT];
    Script scripts[VW_SCRIPT_LIMIT];
    bool busy, has_frame;
    uint64_t frame, now;
} mod;

bool vw_in_script(void)
{
    return current != NULL;
}

bool vw_idle_driver(void)
{
    return driver && !mod.busy;
}

bool vw_participant(void)
{
    return driver || current;
}

void scriptRegister(HMODULE module, void (*fn)(void))
{
    if (!vw_participant() || module != mod.module || !fn) return;
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        if (!s->fn && !s->started) {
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
    current->fn();
    pthread_mutex_lock(&lock);
    current->fn = NULL;
    current->state = STOP;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    return NULL;
}

void scriptWait(DWORD ms)
{
    if (!current) return;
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
        dispatch(&s->call);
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

static void reset(void)
{
    vw_input_reset();
    if (mod.root >= 0) close(mod.root);
    memset(&mod, 0, sizeof mod);
    driver = false;
    atomic_flag_clear(&occupied);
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
    mod.busy = true;
    mod.root = host->storage_dir ? vw_private_dir(host->storage_dir) : -1;
    if ((host->storage_dir && mod.root < 0) ||
        (entry && !entry(module, DLL_PROCESS_ATTACH, NULL))) {
        reset();
        return false;
    }
    if (on_load) on_load();
    mod.busy = false;
    return true;
}

bool vw_script_tick(uint64_t frame, uint64_t now_ms)
{
    if (!driver || mod.busy || (mod.has_frame && frame <= mod.frame) || now_ms < mod.now)
        return false;
    mod.busy = mod.has_frame = true;
    mod.frame = frame;
    mod.now = now_ms;
    reap();
    bool ran = false;
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        s->ready = s->fn && now_ms - s->yielded >= s->delay;
    }
    for (unsigned i = 0; i < VW_SCRIPT_LIMIT; ++i) {
        Script *s = &mod.scripts[i];
        if (s->ready && s->fn) ran |= resume(s);
    }
    reap();
    mod.busy = false;
    return ran;
}

bool vw_tick(uint64_t now_ms)
{
    return driver && vw_script_tick(mod.has_frame ? mod.frame + 1 : 0, now_ms);
}

void vw_detach(void)
{
    if (!driver || mod.busy) return;
    mod.busy = true;
    scriptUnregister(mod.module);
    reap();
    if (mod.entry) mod.entry(mod.module, DLL_PROCESS_DETACH, NULL);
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
    if (!current) return;
    current->call.handler = lookup(id);
    current->call.count = 0;
    memset(current->call.args, 0, sizeof current->call.args);
}

void nativePush64(uint64_t cell)
{
    if (!current || !current->call.handler) return;
    Call *call = &current->call;
    if (call->count == 8) call->handler = 0; /* poison, don't truncate */
    else call->args[call->count++] = cell;
}

uint64_t *nativeCall(void)
{
    if (!current || !current->call.handler) return NULL;
    pthread_mutex_lock(&lock);
    current->state = REQUEST;
    pthread_cond_broadcast(&changed);
    while (current->state == REQUEST) pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
    return current->call.ok ? current->call.result : NULL;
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

void *getGameImage(size_t *size)
{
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