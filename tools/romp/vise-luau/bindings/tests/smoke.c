#include "vise_script_manager.h"
#include <lualib.h>
#include <luacode.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Run from bindings/. This deliberately loads the original, unmodified files. */
static vise_tick_fn tick_fn;
static void *tick_ud;
static unsigned log_count, player_calls, pad_calls;
enum fixture_kind { ORIGINAL, FAN_NIL, MOCK_MODULES, MOCK_NATIVES };
static enum fixture_kind current;

static vise_status_t VISE_CALL resolve(void *ctx, vise_str_view_t name, uint64_t *hash)
{
    (void)ctx;
    const char *names[] = {"PLAYER::PLAYER_PED_ID", "PAD::IS_CONTROL_PRESSED", "PLAYER::PLAYER_ID",
                           "PLAYER::SET_PLAYER_INVINCIBLE", "PED::SET_PED_CAN_RAGDOLL"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        if (name.len == strlen(names[i]) && !memcmp(name.data, names[i], name.len)) {
            *hash = i + 1;
            return VISE_OK;
        }
    }
    return VISE_ERR_NOT_FOUND;
}

static vise_status_t VISE_CALL invoke(void *ctx, uint64_t hash, vise_native_ctx_v1 *call)
{
    (void)ctx;
    switch (hash) {
    case 1:
        ++player_calls;
        call->returns[0] = 1;
        call->return_count = 2;
        break;
    case 2:
        ++pad_calls;
        call->return_count = 1; /* geen knop ingedrukt */
        break;
    case 3: call->return_count = 1; break;
    case 4: case 5: break; /* geen effect bij unload */
    default: return VISE_ERR_NOT_FOUND;
    }
    return VISE_OK;
}

static uint64_t clock_us;

static void VISE_CALL log_message(void *ctx, vise_log_level_t level, vise_str_view_t msg)
{
    (void)ctx;
    ++log_count;
    printf("  host log level=%d: %.*s\n", (int)level, (int)msg.len, msg.data);
}

static vise_status_t VISE_CALL register_tick(void *ctx, vise_tick_fn fn, void *ud, vise_handle_t *out)
{
    (void)ctx;
    assert(!tick_fn && fn && out);
    tick_fn = fn;
    tick_ud = ud;
    memset(out, 0, sizeof *out);
    return VISE_OK;
}

static vise_status_t VISE_CALL unregister_tick(void *ctx, vise_handle_t handle)
{
    (void)ctx;
    (void)handle;
    tick_fn = NULL;
    tick_ud = NULL;
    return VISE_OK;
}

static vise_status_t VISE_CALL query(void *ctx, vise_str_view_t key, int32_t *present)
{
    static const char *absent[] = {"natives", "ui", "audio", "gameui", "camera"};
    (void)ctx;
    *present = 1;
    if (current == MOCK_NATIVES && key.len == 7 && !memcmp(key.data, "natives", 7))
        return VISE_OK;
    for (size_t i = 0; i < sizeof absent / sizeof absent[0]; ++i)
        if (key.len == strlen(absent[i]) && !memcmp(key.data, absent[i], key.len))
            *present = 0;
    return VISE_OK;
}

static uint64_t now_us(void *ctx)
{
    (void)ctx;
    return clock_us;
}

static int file(void *ctx, const char *directory, size_t index, vise_script_file *out)
{
    (void)directory;
    if (index)
        return 0;
    *out = *(vise_script_file *)ctx;
    return 1;
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END)) {
        fclose(f);
        return NULL;
    }
    long length = ftell(f);
    if (length < 0 || fseek(f, 0, SEEK_SET)) {
        fclose(f);
        return NULL;
    }
    char *source = malloc((size_t)length + 1);
    if (!source) {
        fclose(f);
        return NULL;
    }
    size_t read = fread(source, 1, (size_t)length, f);
    int ok = read == (size_t)length && !ferror(f);
    fclose(f);
    if (!ok) {
        free(source);
        return NULL;
    }
    source[read] = 0;
    *len = read;
    return source;
}

static void smoke(const char *name, const char *path, enum fixture_kind fixture)
{
    size_t len = 0, size = 0;
    char *source = read_file(path, &len);
    assert(source);
    current = fixture;
    if (fixture == MOCK_MODULES) {
        const char prelude[] =
            "local function require(name) local function noop() end "
            "return {load=noop, startup=noop, set_info=noop, init=noop} end\n";
        size_t extra = sizeof prelude - 1;
        char *combined = malloc(len + extra + 1);
        assert(combined);
        memcpy(combined, prelude, extra);
        memcpy(combined + extra, source, len + 1);
        free(source);
        source = combined;
        len += extra;
    } else if (fixture != ORIGINAL) {
        /* Explicit offline template fixture. Keep original input unchanged. */
        char *marker = strstr(source, "--FAN--");
        assert(marker);
        memcpy(marker, "nil    ", 7);
    }
    char *bytecode = luau_compile(source, len, NULL, &size);
    assert(bytecode);
    lua_State *vm = luaL_newstate();
    assert(vm);
    int syntax = luau_load(vm, name, bytecode, size, 0);
    printf("%s%s: compile=%s", path, fixture == MOCK_MODULES ? " [require fixture]" :
           fixture == MOCK_NATIVES ? " [FAN=nil + fake natives]" : fixture ? " [FAN=nil fixture]" : "",
           syntax ? "ERROR" : "OK");
    if (syntax)
        printf(" message=%s", lua_tostring(vm, -1));
    putchar('\n');
    lua_close(vm);

    vise_host_api_v1 host = {0};
    if (fixture == MOCK_NATIVES) {
        host.resolve_native_name = resolve;
        host.invoke_native = invoke;
    }
    host.log = log_message;
    host.register_tick = register_tick;
    host.unregister_tick = unregister_tick;
    host.query_capability = query;
    vise_script_file entry = {name, (const uint8_t *)bytecode, size};
    vise_script_config cfg = vise_script_manager_defaults();
    cfg.bytecode_limit = 256 * 1024; /* refs include the 68 KiB web_swing template */
    cfg.host = &host;
    cfg.file = file;
    cfg.file_ctx = &entry;
    cfg.now_us = now_us;
    cfg.time_us = 0;
    vise_script_manager *manager = NULL;
    assert(vise_script_manager_init(&manager, &cfg));
    log_count = 0;
    int loaded = vise_script_manager_load_all(manager);
    free(bytecode);
    vise_script_status status;
    assert(vise_script_manager_status(manager, name, &status));
    printf("%s: load=%s enabled=%d errors=%u last=%s\n", name,
           loaded ? "OK" : "ERROR", status.enabled, status.errors,
           status.last_error[0] ? status.last_error : "(none)");
    for (unsigned i = 0; i < 3; ++i) {
        clock_us += 16667;
        assert(tick_fn);
        tick_fn(tick_ud, 1.0 / 60.0);
        assert(vise_script_manager_status(manager, name, &status));
        printf("%s: tick=%u enabled=%d ticks=%llu errors=%u last=%s\n", name,
               i + 1, status.enabled, (unsigned long long)status.ticks, status.errors,
               status.last_error[0] ? status.last_error : "(none)");
    }
    printf("%s: host_logs=%u\n", name, log_count);
    if (fixture)
        assert(!syntax && loaded && status.enabled && status.ticks == 3 && !status.errors);
    if (fixture == MOCK_NATIVES) {
        printf("  before unload: player_calls=%u pad_calls=%u\n", player_calls, pad_calls);
        assert(player_calls == 3 && pad_calls == 9);
    }
    assert(vise_script_manager_shutdown(&manager));
    free(source);
}

int main(void)
{
    setbuf(stdout, NULL);
    smoke("vicecam", "../ref/vicecam.luau", ORIGINAL);
    smoke("web_swing", "../ref/web_swing.template.luau", ORIGINAL);
    smoke("vicecam_mock", "../ref/vicecam.luau", MOCK_MODULES);
    smoke("web_swing_fan_nil", "../ref/web_swing.template.luau", FAN_NIL);
    smoke("web_swing_mock", "../ref/web_swing.template.luau", MOCK_NATIVES);
    return 0;
}
