#include "ps5_vise_host.h"
#include "vise_script_manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, cases;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        checks++;                                                                                            \
        if (!(x)) {                                                                                          \
            fprintf(stderr, "FAIL %d %s\n", __LINE__, #x);                                                   \
            exit(1);                                                                                         \
        }                                                                                                    \
    } while (0)
#define B "vise.on_tick(function() vise.log('B') end)"
#define A "function on_tick(dt) assert(dt==0.25) vise.log('A') end"
static ps5_vise_host_t host;
static vise_script_manager *m;
static vise_script_config cfg;
static vise_script_file files[3];
static char logs[256], error[352];
static uint64_t now, delta;
static uint64_t clock_us(void *ctx) {
    (void)ctx;
    now += delta;
    return now;
}
static void logger(void *ud, vise_log_level_t level, const char *msg, size_t n) {
    (void)ud;
    if (level == VISE_LOG_ERROR) {
        snprintf(error, sizeof error, "%.*s", (int)n, msg);
        return;
    }
    CHECK(n + strlen(logs) < sizeof logs);
    strncat(logs, msg, n);
}
static int provider(void *ctx, const char *dir, size_t i, vise_script_file *out) {
    CHECK(!strcmp(dir, "/data/leonida/scripts/"));
    vise_script_file *list = ctx;
    if (i >= 3 || !list[i].name)
        return 0;
    *out = list[i];
    return 1;
}
static void setup(const char *title, const char *a) {
    CHECK(vise_script_manager_shutdown(&m));
    CHECK(!host.ticks[0].used);
    printf("case %d %s\n", ++cases, title);
    logs[0] = error[0] = 0;
    delta = 0;
    files[0] = (vise_script_file){"a", a};
    files[1] = (vise_script_file){"b", B};
    files[2] = (vise_script_file){0};
    cfg = vise_script_manager_defaults();
    cfg.host = ps5_vise_host_api(&host);
    cfg.file = provider;
    cfg.file_ctx = files;
    cfg.interrupt_limit = 1000;
}
static void start(bool expected) {
    CHECK(vise_script_manager_init(&m, &cfg));
    CHECK(vise_script_manager_load_all(m) == expected);
    CHECK(host.ticks[0].used && !host.ticks[1].used);
}
static vise_script_status status(const char *name) {
    vise_script_status st;
    CHECK(vise_script_manager_status(m, name, &st));
    return st;
}
static void tick(void) { ps5_vise_host_run_ticks(&host, 0.25); }
static int32_t capability(void *ctx, const char *name, size_t len) {
    (void)ctx;
    return len == 11 && !memcmp(name, "script_tick", 11);
}
int main(void) {
    setbuf(stdout, NULL);
    ps5_vise_backend_t be = {.log = logger, .has_capability = capability};
    ps5_vise_host_init(&host, &be);
    setup("independent globals", "x=42 function on_tick() assert(x==42) end");
    files[1].source = "x=7 function on_tick() assert(x==7) end";
    start(true);
    tick();
    CHECK(!status("a").errors && !status("b").errors);
    setup("order and dt", A);
    start(true);
    tick();
    tick();
    CHECK(!strcmp(logs, "ABAB"));
    setup("fault isolation", "function on_tick() error('oops') end");
    start(true);
    tick();
    CHECK(strstr(status("a").last_error, "oops"));
    CHECK(status("a").enabled);
    CHECK(!strcmp(logs, "B"));
    setup("watchdog", "function on_tick() error({}) end");
    cfg.watchdog = 2;
    start(true);
    tick();
    tick();
    tick();
    CHECK(!status("a").enabled);
    CHECK(status("a").ticks == 2);
    CHECK(strstr(error, "disabled"));
    CHECK(!strcmp(logs, "BBB"));
    setup("streak reset", "local n=0 function on_tick() n+=1 if n~=2 then error('bad') end end");
    cfg.watchdog = 2;
    start(true);
    tick();
    tick();
    tick();
    CHECK(status("a").enabled && status("a").consecutive == 1 && status("a").errors == 2);
    setup("loop", "function on_tick() while true do end end");
    start(true);
    tick();
    CHECK(status("a").interrupts >= 1000);
    CHECK(strstr(error, "budget"));
    CHECK(!strcmp(logs, "B"));
    setup("time", "function on_tick() while true do end end");
    cfg.now_us = clock_us;
    start(true);
    delta = 500;
    tick();
    CHECK(status("a").interrupts < 1000 && status("a").errors == 1);
    CHECK(status("b").ticks == 1);
    setup("quota", "function on_tick() buffer.create(2000000) end");
    cfg.memory_limit = 512 * 1024;
    start(true);
    tick();
    CHECK(strstr(error, "memory"));
    CHECK(status("a").memory > 0 && status("a").peak <= cfg.memory_limit);
    CHECK(!strcmp(logs, "B"));
    setup("tiny quota", A);
    cfg.memory_limit = 1;
    start(false);
    CHECK(!status("a").enabled && !status("a").memory);
    setup("reload", A);
    start(true);
    tick();
    files[0].source = B;
    CHECK(vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "ABBB"));
    setup("missing", A);
    start(true);
    vise_script_status st;
    CHECK(!vise_script_manager_status(m, "x", &st));
    CHECK(!vise_script_manager_reload(m, "x"));
    files[0].name = NULL;
    CHECK(!vise_script_manager_reload(m, "a"));
    setup("lifecycle", A);
    start(true);
    CHECK(!vise_script_manager_init(&m, &cfg));
    CHECK(vise_script_manager_shutdown(&m));
    tick();
    CHECK(!*logs);
    start(true);
    tick();
    CHECK(!strcmp(logs, "AB"));
    setup("hot", "local n=0 vise.hot.keep(function() return {n=n, data={true,'a\\0b'}} end) function "
                 "on_tick() n+=1 end");
    start(true);
    tick();
    tick();
    files[0].source =
        "local t=vise.hot.take() assert(t.n==2 and t.data[1] and #t.data[2]==3 and vise.hot.take()==nil) " A;
    CHECK(vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "BBAB"));
    setup("bad reload", A);
    start(true);
    files[0].source = "syntax !";
    CHECK(!vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "AB"));
    setup("bad initial", "error('boot')");
    start(false);
    tick();
    CHECK(!status("a").enabled);
    CHECK(!strcmp(logs, "B"));
    files[0].source = A;
    CHECK(vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "BAB"));
    setup("load loop", "while true do end");
    start(false);
    tick();
    CHECK(strstr(error, "budget"));
    CHECK(!strcmp(logs, "B"));
    setup("cycle", "vise.hot.keep(function() local a={} a.a=a return a end) " A);
    start(true);
    CHECK(!vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "AB"));
    setup("duplicate", A);
    files[2] = files[0];
    start(false);
    tick();
    CHECK(!strcmp(logs, "AB"));
    setup("caught loop", "function on_tick() pcall(function() while true do end end) end");
    start(true);
    tick();
    CHECK(status("a").errors == 1);
    CHECK(!strcmp(logs, "B"));
    CHECK(vise_script_manager_shutdown(&m));
    setup("invalid candidate skips capture", "vise.hot.keep(function() vise.log('X') end) " A);
    start(true);
    files[0].source = "syntax !";
    CHECK(!vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "AB"));
    setup("clock regression", A);
    cfg.now_us = clock_us;
    start(true);
    now = 100000;
    delta = UINT64_MAX;
    tick();
    CHECK(!strcmp(logs, "AB"));
    CHECK(status("a").errors == 0);
    setup("capture timeout preserves old VM", "vise.hot.keep(function() while true do end end) " A);
    cfg.watchdog = 1;
    start(true);
    CHECK(!vise_script_manager_reload(m, "a"));
    tick();
    CHECK(!strcmp(logs, "AB"));
    CHECK(status("a").enabled);
    setup("budget watchdog", "function on_tick() while true do end end");
    start(true);
    tick();
    tick();
    tick();
    tick();
    CHECK(!status("a").enabled && status("a").errors == 3);
    CHECK(!strcmp(logs, "BBBB"));
    CHECK(vise_script_manager_shutdown(&m));
    printf("PASS %d cases, %d checks\n", cases, checks);
}
