#include "luau_embed.h"
#include <stdio.h>
#include <string.h>

static double add(double x, double y) { return x + y; }

static int load(le_vm* vm, const char* path, char* err, size_t cap)
{
    /* Bounded test fixtures. The buffer expires before le_run. */
    char buf[8192];
    FILE* file = fopen(path, "rb");
    if (!file)
    {
        perror(path);
        return 1;
    }
    size_t n = fread(buf, 1, sizeof(buf), file);
    int bad = !feof(file) || ferror(file) || !n || !memchr(buf, 0, n);
    fclose(file);
    if (bad)
        return 1;
    printf("%s bytes=%zu version=%u\n", path, n, (unsigned char)buf[0]);
    return le_load_bytecode(vm, buf, n, err, cap);
}

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL %s (%s)\n", #test, err); goto done; \
} } while (0)

int main(void)
{
    le_memory mem;
    le_vm* vm = le_create_tracked(&mem);
    char err[256] = {0};
    double value = 0;
    int failed = 1;
    CHECK(vm && mem.current);
    printf("created current=%zu\n", mem.current);
    CHECK(!le_register(vm, "c_add", add));
    CHECK(!le_set_number(vm, "n", 20));
    CHECK(!le_set_bool(vm, "enabled", 1));
    CHECK(!le_set_string(vm, "label", "22"));
    CHECK(!load(vm, "build/vm/answer.luauc", err, sizeof(err)));
    CHECK(le_load_bytecode(vm, "", 0, err, sizeof(err)) && *err);
    CHECK(le_run(vm, NULL, err, sizeof(err)) && strstr(err, "no pending"));
    CHECK(le_load_bytecode(vm, "\xff", 1, err, sizeof(err)) && strstr(err, "version mismatch"));
    printf("rejected %s\n", err);
    CHECK(!load(vm, "build/vm/test_tick.luauc", err, sizeof(err)));
    CHECK(!le_run(vm, &value, err, sizeof(err)) && value == 42);
    printf("chunk=%g current=%zu\n", value, mem.current);
    for (int i = 1; i <= 3; ++i)
    {
        CHECK(!le_tick(vm, 0.25, &value, err, sizeof(err)) && value == i + 0.25);
        printf("tick %d=%g current=%zu\n", i, value, mem.current);
    }
    CHECK(!le_get_number(vm, "counter", &value) && value == 3);
    printf("counter=%g\n", value);
    CHECK(!load(vm, "build/vm/error.luauc", err, sizeof(err)));
    CHECK(le_run(vm, NULL, err, sizeof(err)) && strstr(err, "chunk failed"));
    printf("caught %s\n", err);
    CHECK(le_tick(vm, 0, NULL, err, sizeof(err)) && strstr(err, "tick failed"));
    printf("caught %s\n", err);
    CHECK(!load(vm, "build/vm/answer.luauc", err, sizeof(err)));
    CHECK(!le_run(vm, &value, err, sizeof(err)) && value == 42 && !*err);
    printf("recovered=%g current=%zu\n", value, mem.current);
    CHECK(mem.current && mem.peak >= mem.current);
    failed = 0;
done:
    le_destroy(vm);
    printf("closed current=%zu peak=%zu\n", mem.current, mem.peak);
    return failed || mem.current != 0;
}
