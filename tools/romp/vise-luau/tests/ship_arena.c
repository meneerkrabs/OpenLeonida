/* Host-only: measure the menu allocator, not RSS or just the Lua quota. */
#include "ps5_vise_host.h"
#include "vise_script_manager.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int ol_libc_set_arena(void *, size_t);
size_t ol_libc_arena_stats(size_t *, size_t *);
void *olt_malloc(size_t);
void olt_free(void *);

static _Alignas(16) unsigned char arena[576 * 1024];
static ps5_vise_host_t host;
static const char *button;

static int32_t capability(void *ud, const char *name, size_t n) {
    (void)ud;
    return (n == 11 && !memcmp(name, "script_tick", n)) || (n == 7 && !memcmp(name, "gamepad", n));
}
static int down(void *ud, const char *name, size_t n) {
    (void)ud;
    return button && n == strlen(button) && !memcmp(name, button, n);
}
static int no_files(void *ud, const char *dir, size_t i, vise_script_file *out) {
    (void)ud; (void)dir; (void)i; (void)out;
    return 0;
}

/* The allocator reports used payload only. Read its two-size_t block headers
 * without allocating: a trial allocation would change the peak. */
static void report(const char *stage) {
    size_t cur, peak, used = 0, largest = 0, run = 0, offset = 0;
    assert(ol_libc_arena_stats(&cur, &peak) == sizeof arena);
    while (offset < sizeof arena) {
        size_t block[2];
        assert(sizeof arena - offset >= sizeof block);
        memcpy(block, arena + offset, sizeof block);
        offset += sizeof block;
        assert(block[0] <= sizeof arena - offset && block[1] <= 1);
        offset += block[0];
        if (block[1]) { used += block[0]; run = 0; }
        else {
            run += block[0] + (run ? sizeof block : 0);
            if (run > largest) largest = run;
        }
    }
    assert(cur == used);
    printf("%s: current=%zu peak=%zu largest=%zu\n", stage, cur, peak, largest);
}

static void plan(void) {
    const size_t cells = 141 * 171;
    void *best = olt_malloc(cells * sizeof(uint32_t));
    void *parent = best ? olt_malloc(cells * sizeof(size_t)) : NULL;
    printf("plan: best=%s parent=%s\n", best ? "ok" : "failed",
           !best ? "not attempted" : parent ? "ok" : "failed");
    report("with plan allocations");
    olt_free(parent);
    olt_free(best);
}

int main(int argc, char **argv) {
    assert((argc == 2 || argc == 3) && ol_libc_set_arena(arena, sizeof arena));
    printf("arena=%zu parent width=%zu\n", sizeof arena, sizeof(size_t));
    if (!strcmp(argv[1], "empty")) { plan(); return 0; }
    ps5_vise_backend_t backend = {.has_capability = capability};
    ps5_vise_host_init(&host, &backend);
    vise_script_config cfg = vise_script_manager_defaults();
    cfg.host = ps5_vise_host_api(&host);
    cfg.file = no_files;
    cfg.pad.is_down = down;
    cfg.max_scripts = 4;
    cfg.memory_limit = 1024 * 1024;
    vise_script_manager *manager = NULL;
    assert(vise_script_manager_init(&manager, &cfg));
    /* Mirror fs_read_done: release the 64 KiB staging block before VM boot. */
    FILE *f = fopen(argv[1], "rb");
    unsigned char *stage = olt_malloc(65536);
    assert(f && stage);
    size_t n = fread(stage, 1, 65536, f);
    assert(n && feof(f) && !ferror(f) && !fclose(f));
    unsigned char *code = olt_malloc(n);
    assert(code);
    memcpy(code, stage, n);
    olt_free(stage);
    assert(vise_script_manager_load_bytecode(manager, "shop", code, n));
    olt_free(code);
    report("shop loaded");
    void *reserve = NULL;
    if (argc == 3) {
        assert(!strcmp(argv[2], "reserve"));
        reserve = olt_malloc(32 * 1024);
        assert(reserve);
        report("32 KiB reserved");
    }
    ps5_vise_host_run_ticks(&host, 0.125);
    for (int page = 0; page < 49; ++page) {
        for (int i = 0; i < 32; ++i) {
            button = i == 31 ? "right" : "down";
            ps5_vise_host_run_ticks(&host, 0.125);
            button = NULL;
            ps5_vise_host_run_ticks(&host, 0.125);
        }
    }
    vise_script_status st;
    assert(vise_script_manager_status(manager, "shop", &st) && st.enabled && !st.errors);
    printf("bytecode=%zu ticks=%llu VM peak=%zu\n", n, (unsigned long long)st.ticks, st.peak);
    report("after navigation");
    if (!reserve) plan();
    olt_free(reserve);
    assert(vise_script_manager_shutdown(&manager));
    report("shutdown");
    size_t cur;
    ol_libc_arena_stats(&cur, NULL);
    assert(cur == 0);
    return 0;
}
