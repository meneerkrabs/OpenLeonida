#include <cstdlib>
extern "C" {
#include <luacode.h>
}

// The C entry point allocates C++ strings and may throw on compiler OOM.
extern "C" char *vise_compile(const char *source, size_t length, size_t *size) noexcept {
    try {
        return luau_compile(source, length, nullptr, size);
    } catch (...) {
        return nullptr;
    }
}
