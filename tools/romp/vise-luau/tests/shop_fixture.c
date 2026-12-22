/* The standalone shop needs only the VM, menu script manager and VISE bindings. */
#include "luau_embed.h"
#include "ps5_vise_host.h"
#include "vise_script_manager.h"
#include <lualib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL shop %d %s\n", __LINE__, #x); exit(1); } } while (0)

static ps5_vise_host_t host;
static const char *button;
static char message[49];
static unsigned char shop[65536], tests[65536];

static int no_files(void *ctx, const char *dir, size_t index, vise_script_file *out) {
    (void)ctx; (void)dir; (void)index; (void)out;
    return 0;
}

static int32_t capability(void *ctx, const char *name, size_t n) {
    (void)ctx;
    return (n == 11 && !memcmp(name, "script_tick", n)) || (n == 7 && !memcmp(name, "gamepad", n));
}

static int pad_down(void *ctx, const char *name, size_t n) {
    (void)ctx;
    return button && n == strlen(button) && !memcmp(name, button, n);
}

static void record(void *ctx, vise_log_level_t level, const char *msg, size_t n) {
    (void)ctx;
    if (level == VISE_LOG_ERROR) fprintf(stderr, "shop error: %.*s\n", (int)n, msg);
    CHECK(level == VISE_LOG_INFO && n && n < sizeof message && !message[0]);
    memcpy(message, msg, n);
    message[n] = 0;
}

static size_t read_chunk(const char *path, unsigned char *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) perror(path);
    CHECK(f);
    size_t n = fread(buf, 1, cap, f);
    CHECK(feof(f) && !ferror(f) && n > 1 && buf[0] == 14 && !fclose(f));
    return n;
}

/* The manager discards chunk return values. Pass the same compiled shop's
 * constructor directly to the Luau assertions in a fresh, offline VM. */
static void shop_rules(size_t size) {
    lua_State *L = luaL_newstate();
    CHECK(L);
    luaL_openlibs(L);
    luaL_sandbox(L);
    luaL_sandboxthread(L);
    char error[256];
    size_t n = read_chunk("build/vm/shop_test.luauc", tests, sizeof tests);
    CHECK(!le_load_bytecode_state(L, "shop_test", (char *)tests, n, error, sizeof error));
    CHECK(!le_load_bytecode_state(L, "shop", (char *)shop, size, error, sizeof error));
    if (lua_pcall(L, 1, 0, 0)) {
        fprintf(stderr, "FAIL shop: %s\n", lua_tostring(L, -1));
        exit(1);
    }
    lua_close(L);
}

static void press(const char *key, const char *expected) {
    message[0] = 0;
    button = key;
    ps5_vise_host_run_ticks(&host, 0.125);
    ps5_vise_host_run_ticks(&host, 0.125); /* holding must not repeat */
    button = NULL;
    ps5_vise_host_run_ticks(&host, 0.125);
    if (expected) {
        if (strcmp(message, expected)) fprintf(stderr, "shop %s: %s\n", key, message);
        CHECK(!strcmp(message, expected));
    } else {
        CHECK(!strncmp(message, "price $", 7) && strstr(message, " bal=$3000 "));
    }
}

int main(void) {
    size_t size = read_chunk("build/vm/shop.luauc", shop, sizeof shop);
    shop_rules(size);
    ps5_vise_backend_t backend = {.log = record, .has_capability = capability};
    ps5_vise_host_init(&host, &backend);
    vise_script_manager *manager = NULL;
    vise_script_config config = vise_script_manager_defaults();
    config.host = ps5_vise_host_api(&host);
    config.file = no_files;
    config.pad.is_down = pad_down;
    config.memory_limit = 512 * 1024;
    CHECK(vise_script_manager_init(&manager, &config));
    CHECK(vise_script_manager_load_bytecode(manager, "shop", shop, size));
    /* Allow two temporary bytecode copies and 20 KiB for the manager. This
     * is a host regression budget, not proof of shared arena headroom. */
    vise_script_status st;
    CHECK(vise_script_manager_status(manager, "shop", &st));
    size_t load_peak = st.peak;
    CHECK(load_peak + 2 * size + 20 * 1024 <= config.memory_limit);
    ps5_vise_host_run_ticks(&host, 0.125);
    CHECK(!strcmp(message, "price $1500 bal=$3000 cat"));
    press("cross", "buy $1500 bal=$1500 cat");
    press("cross", "AlreadyOwned bal=$1500 cat");
    press("down", "price $3000 bal=$1500 dog");
    press("cross", "InsufficientFunds bal=$1500 dog");
    press("circle", "NotOwned bal=$1500 dog");
    press("up", "owned $1500 bal=$1500 cat");
    press("circle", "sell $1500 bal=$3000 cat");
    press("up", "price $4500 bal=$3000 pet_australian_shepherd");
    press("down", "price $1500 bal=$3000 cat");
    press("left", "price $500000 bal=$3000 pandamed_platinum");
    press("right", "price $1500 bal=$3000 cat");
    press("right", "price $5500 bal=$3000 pet_belgian_malinois");
    press("right", "price $450 bal=$3000 a0f6d6a7 Scorpio Nipper .38");

    /* Exercise every page under sustained navigation, including short pages. */
    for (int page = 0; page < 49; ++page) {
        for (int row = 1; row < 32; ++row) press("down", NULL);
        press("right", NULL);
    }
    CHECK(!strcmp(message, "price $450 bal=$3000 a0f6d6a7 Scorpio Nipper .38"));
    CHECK(vise_script_manager_status(manager, "shop", &st));
    CHECK(st.enabled && !st.errors && st.peak <= config.memory_limit);
    CHECK(vise_script_manager_shutdown(&manager));
    printf("SHOP PASS rules + pad, bytecode=%zu load=%zu VM peak=%zu\n", size, load_peak, st.peak);
    return 0;
}
