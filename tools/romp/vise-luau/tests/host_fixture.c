#include "ps5_vise_host.h"
#include "vise_script_manager.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char bytes[8192];
static size_t length;
static char output[16];
static size_t used;

static int provider(void *ctx, const char *dir, size_t index, vise_script_file *out) {
    (void)ctx;
    assert(!strcmp(dir, "/data/leonida/scripts/"));
    if (index) return 0;
    FILE *f = fopen("build/vm/host.luauc", "rb");
    assert(f);
    length = fread(bytes, 1, sizeof bytes, f);
    assert(feof(f) && !ferror(f) && length && bytes[0] == 14);
    assert(fclose(f) == 0);
    *out = (vise_script_file){"host", "fixture"};
    return 1;
}

// Test double for the source manager's compiler. Only this fixture is accepted.
char *vise_compile(const char *token, size_t n, size_t *size) {
    assert(n == 7 && !memcmp(token, "fixture", n));
    char *copy = malloc(length);
    assert(copy);
    memcpy(copy, bytes, length);
    *size = length;
    return copy;
}

static int32_t capability(void *ctx, const char *name, size_t n) {
    (void)ctx;
    return n == 11 && !memcmp(name, "script_tick", n);
}

static void record(void *ctx, vise_log_level_t level, const char *msg, size_t n) {
    (void)ctx;
    (void)level;
    assert(n < sizeof output - used);
    memcpy(output + used, msg, n);
    used += n;
}

int main(void) {
    ps5_vise_backend_t backend = {.log = record, .has_capability = capability};
    ps5_vise_host_t host;
    ps5_vise_host_init(&host, &backend);
    vise_script_config config = vise_script_manager_defaults();
    assert(config.memory_limit == 4 * 1024 * 1024);
    config.host = ps5_vise_host_api(&host);
    config.file = provider;
    vise_script_manager *manager = NULL;
    assert(vise_script_manager_init(&manager, &config));
    assert(vise_script_manager_load_all(manager));
    ps5_vise_host_run_ticks(&host, 0.125);
    ps5_vise_host_run_ticks(&host, 0.125);
    vise_script_status status;
    assert(vise_script_manager_status(manager, "host", &status));
    assert(status.enabled && status.ticks == 2 && !status.errors && status.peak <= config.memory_limit);
    assert(vise_script_manager_reload(manager, "host"));
    ps5_vise_host_run_ticks(&host, 0.125);
    assert(vise_script_manager_shutdown(&manager));
    ps5_vise_host_run_ticks(&host, 0.125);
    assert(!manager && !host.ticks[0].used && !strcmp(output, "121"));
    printf("HOST FIXTURE PASS version=%u bytes=%zu events=%s\n", bytes[0], length, output);
}
