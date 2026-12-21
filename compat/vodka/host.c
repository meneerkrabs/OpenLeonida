/* Offline only. A condition-variable handoff preserves a cooperative C
 * script's stack across WAIT, without sleeping or using a wall clock. The
 * worker is NOT a game thread. Only supply trusted, local test handlers. */
#include "host.h"
#include <pthread.h>
#include <string.h>

extern int ol_action_native(uintptr_t, const uint64_t *, int, uint64_t [4]);

/* The caller and worker take turns: the driver owns the state between
 * ticks, the worker during a slice. No lock is held across mod callbacks. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static _Thread_local bool in_script;
static struct {
    const VwHost *host;
    HMODULE module;
    VwEntry entry;
    void (*script)(void);
    pthread_t worker;
    bool started, running, stopping, busy;
    uint64_t now, yielded;
    DWORD delay;
    uintptr_t handler;
    int count;
    uint64_t args[8], result[16];
} mod;

void scriptRegister(HMODULE module, void (*fn)(void))
{
    if (module && module == mod.module && !mod.started && !mod.script)
        mod.script = fn;
}

void scriptUnregister(HMODULE module)
{
    if (module == mod.module) mod.script = NULL;
}

static void yield_locked(void)
{
    mod.running = false;
    pthread_cond_signal(&changed);
}

static void *run_script(void *arg)
{
    (void)arg;
    in_script = true;
    mod.script();
    pthread_mutex_lock(&lock);
    mod.script = NULL; /* Returning ends this script, never restart it. */
    yield_locked();
    pthread_mutex_unlock(&lock);
    return NULL;
}

void scriptWait(DWORD ms)
{
    if (!in_script) return;
    pthread_mutex_lock(&lock);
    mod.handler = 0;
    mod.yielded = mod.now;
    mod.delay = ms;
    yield_locked();
    while (!mod.running && !mod.stopping) pthread_cond_wait(&changed, &lock);
    bool stop = mod.stopping;
    pthread_mutex_unlock(&lock);
    if (stop) pthread_exit(NULL);
}

bool vw_attach(const VwHost *host, HMODULE module, VwEntry entry, void (*on_load)(void))
{
    if (mod.host || !module || !host || (!entry && !on_load) ||
        (!host->table && host->count) || (!host->arena && host->bytes)) return false;
    mod.host = host;
    mod.module = module;
    mod.entry = entry;
    mod.busy = true;
    if (entry && !entry(module, DLL_PROCESS_ATTACH, NULL)) {
        memset(&mod, 0, sizeof mod);
        return false;
    }
    if (on_load) on_load();
    mod.busy = false;
    return true;
}

bool vw_tick(uint64_t now_ms)
{
    if (mod.busy || !mod.script || now_ms < mod.now || now_ms - mod.yielded < mod.delay)
        return false;
    mod.now = now_ms;
    pthread_mutex_lock(&lock);
    mod.busy = mod.running = true;
    if (!mod.started) {
        mod.started = true;
        if (pthread_create(&mod.worker, NULL, run_script, NULL)) {
            mod.started = mod.busy = mod.running = false;
            pthread_mutex_unlock(&lock);
            return false;
        }
    } else {
        pthread_cond_signal(&changed);
    }
    while (mod.running) pthread_cond_wait(&changed, &lock);
    mod.busy = false;
    pthread_mutex_unlock(&lock);
    return true;
}

void vw_detach(void)
{
    if (!mod.host || mod.busy) return;
    mod.busy = true;
    if (mod.started) {
        pthread_mutex_lock(&lock);
        mod.stopping = true;
        pthread_cond_signal(&changed);
        pthread_mutex_unlock(&lock);
        pthread_join(mod.worker, NULL);
    }
    if (mod.entry) mod.entry(mod.module, DLL_PROCESS_DETACH, NULL);
    memset(&mod, 0, sizeof mod);
}

static uintptr_t lookup(uint64_t id)
{
    if (mod.host && id) {
        for (size_t i = 0; i < mod.host->count; ++i)
            if (mod.host->table[i].id == id) return (uintptr_t)mod.host->table[i].handler;
    }
    return 0;
}

BOOL nativeExists(uint64_t id)
{
    return lookup(id) != 0;
}

void nativeInit(uint64_t id)
{
    if (!in_script) return;
    mod.handler = lookup(id);
    mod.count = 0;
    memset(mod.args, 0, sizeof mod.args);
}

void nativePush64(uint64_t cell)
{
    if (!in_script || !mod.handler) return;
    if (mod.count == 8) mod.handler = 0; /* poison, don't truncate */
    else mod.args[mod.count++] = cell;
}

uint64_t *nativeCall(void)
{
    if (!in_script || !mod.handler) return NULL;
    uintptr_t handler = mod.handler;
    mod.handler = 0;
    memset(mod.result, 0, sizeof mod.result);
    return ol_action_native(handler, mod.args, mod.count, mod.result) ? mod.result : NULL;
}

static bool in_arena(const void *p, size_t n)
{
    if (!mod.host || !p || !n || n > mod.host->bytes || n > 64u * 1024u * 1024u) return false;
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

void logLine(const char *msg)
{
    if (msg && mod.host && mod.host->log) mod.host->log(msg);
}
