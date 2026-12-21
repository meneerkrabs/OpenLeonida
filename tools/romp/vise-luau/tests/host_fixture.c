#include "ps5_vise_host.h"
#include "vise_script_manager.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr, "FAIL %d %s\n", __LINE__, #x); exit(1); } } while (0)

static ps5_vise_host_t host;
static vise_script_manager *manager;
static vise_script_config config;
static char logs[128], error[352];
static size_t log_used;
static int mode; /* 0 files, 1 wrong version, 2 truncated, 3 garbage */
static const char *paths[2] = {"tests/scripts/example.luauc", "tests/scripts/fault.luauc"};
static const char *names[2] = {"example", "fault"};
static int file_count;
static unsigned char fbuf[2][65536];
static size_t flen[2];
static const unsigned char badversion[2] = {0x0d, 0x00};
static const unsigned char garbage[4] = {14, 0, 0, 0};

static int provider(void *ctx, const char *dir, size_t index, vise_script_file *out) {
    (void)ctx;
    CHECK(!strcmp(dir, "/data/leonida/scripts/"));
    if (mode == 1) {
        if (index) return 0;
        *out = (vise_script_file){"bad", badversion, sizeof badversion};
        return 1;
    }
    if (mode == 2) {
        if (index) return 0;
        FILE *f = fopen(paths[0], "rb");
        CHECK(f);
        flen[0] = fread(fbuf[0], 1, sizeof fbuf[0], f);
        CHECK(feof(f) && !ferror(f) && flen[0] > 2 && !fclose(f));
        *out = (vise_script_file){"trunc", fbuf[0], flen[0] / 2};
        return 1;
    }
    if (mode == 3) {
        if (index) return 0;
        *out = (vise_script_file){"garbage", garbage, sizeof garbage};
        return 1;
    }
    if ((int)index >= file_count) return 0;
    FILE *f = fopen(paths[index], "rb");
    CHECK(f);
    flen[index] = fread(fbuf[index], 1, sizeof fbuf[index], f);
    CHECK(feof(f) && !ferror(f) && flen[index] > 1 && fbuf[index][0] == 14);
    CHECK(!fclose(f));
    *out = (vise_script_file){names[index], fbuf[index], flen[index]};
    return 1;
}

static int32_t capability(void *ctx, const char *name, size_t n) {
    (void)ctx;
    return n == 11 && !memcmp(name, "script_tick", n);
}

static void record(void *ctx, vise_log_level_t level, const char *msg, size_t n) {
    (void)ctx;
    if (level == VISE_LOG_ERROR) {
        snprintf(error, sizeof error, "%.*s", (int)n, msg);
        return;
    }
    CHECK(n < sizeof logs - log_used);
    memcpy(logs + log_used, msg, n);
    log_used += n;
    logs[log_used] = 0;
}

static void reset(int provider_mode, int count) {
    CHECK(vise_script_manager_shutdown(&manager));
    CHECK(!host.ticks[0].used && !host.ticks[1].used);
    mode = provider_mode;
    file_count = count;
    logs[0] = 0;
    log_used = 0;
    error[0] = 0;
    config = vise_script_manager_defaults();
    config.host = ps5_vise_host_api(&host);
    config.file = provider;
    config.file_ctx = NULL;
}

static void start(bool expected) {
    CHECK(vise_script_manager_init(&manager, &config));
    CHECK(vise_script_manager_load_all(manager) == expected);
    CHECK(host.ticks[0].used && !host.ticks[1].used);
}

static vise_script_status status(const char *name) {
    vise_script_status st;
    CHECK(vise_script_manager_status(manager, name, &st));
    return st;
}

static void tick(void) { ps5_vise_host_run_ticks(&host, 0.125); }

int main(void) {
    setbuf(stdout, NULL);
    ps5_vise_backend_t backend = {.log = record, .has_capability = capability};
    ps5_vise_host_init(&host, &backend);
    vise_script_config defaults = vise_script_manager_defaults();
    CHECK(defaults.bytecode_limit == 64 * 1024);
    CHECK(defaults.memory_limit == 4 * 1024 * 1024);

    /* invalid bytecode: wrong version, truncated and garbage must fail without crashing */
    reset(1, 0);
    start(false);
    { vise_script_status st = status("bad"); CHECK(!st.enabled && st.errors == 1 && strstr(st.last_error, "version")); }
    tick(); tick(); tick();
    reset(2, 0);
    start(false);
    { vise_script_status st = status("trunc"); CHECK(!st.enabled && st.errors == 1 && st.last_error[0]); }
    tick();
    reset(3, 0);
    start(false);
    { vise_script_status st = status("garbage"); CHECK(!st.enabled && st.errors == 1 && st.last_error[0]); }
    tick();

    /* valid .luauc, three ticks */
    reset(0, 1);
    start(true);
    { vise_script_status st = status("example"); CHECK(st.enabled && !st.errors); }
    tick(); tick(); tick();
    { vise_script_status st = status("example"); CHECK(st.enabled && st.ticks == 3 && !st.errors && st.peak <= config.memory_limit); }
    CHECK(!strcmp(logs, "123"));

    /* cap on script size */
    reset(0, 1);
    config.bytecode_limit = 16;
    start(false);
    { vise_script_status st = status("example"); CHECK(!st.enabled && strstr(st.last_error, "limit")); }
    reset(0, 1);
    config.bytecode_limit = flen[0];
    start(true);
    tick();
    CHECK(!strcmp(logs, "1"));

    /* reload restarts from fresh state */
    reset(0, 1);
    start(true);
    tick(); tick(); tick();
    CHECK(vise_script_manager_reload(manager, "example"));
    tick(); tick(); tick();
    { vise_script_status st = status("example"); CHECK(st.enabled && st.ticks == 3 && !st.errors); }
    CHECK(!strcmp(logs, "123123"));

    /* direct bytecode injection, the path the console file service uses */
    reset(0, 0);
    CHECK(vise_script_manager_init(&manager, &config));
    CHECK(host.ticks[0].used);
    FILE *f = fopen(paths[0], "rb");
    CHECK(f);
    size_t n = fread(fbuf[0], 1, sizeof fbuf[0], f);
    CHECK(feof(f) && !ferror(f) && n > 1 && fbuf[0][0] == 14 && !fclose(f));
    CHECK(vise_script_manager_load_bytecode(manager, "inject", fbuf[0], n));
    tick(); tick(); tick();
    { vise_script_status st = status("inject"); CHECK(st.enabled && st.ticks == 3 && !st.errors); }
    CHECK(!strcmp(logs, "123"));
    { vise_script_status all; CHECK(vise_script_manager_status(manager, NULL, &all)); CHECK(all.enabled && all.ticks == 3); }

    /* fault isolation: a failing script does not stop its neighbour */
    reset(0, 2);
    start(true);
    tick(); tick(); tick();
    {
        vise_script_status a = status("example"), b = status("fault");
        CHECK(a.enabled && a.ticks == 3 && !a.errors);
        CHECK(b.errors == 3 && !b.enabled);
    }
    CHECK(!strcmp(logs, "123"));

    CHECK(vise_script_manager_shutdown(&manager));
    ps5_vise_host_run_ticks(&host, 0.125);
    CHECK(!manager && !host.ticks[0].used);
    printf("HOST FIXTURE PASS checks=%d logs=%s\n", checks, logs);
    return 0;
}
