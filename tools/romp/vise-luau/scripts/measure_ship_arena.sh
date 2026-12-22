#!/bin/bash
# Optional x86-64 host measurement; never part of a payload or menu build.
set -euo pipefail
cd "$(dirname "$0")/.."
arch=()
case $(uname -s):$(uname -m) in
    Darwin:*) arch=(-arch x86_64) ;; # also works with Rosetta
    Linux:x86_64) ;;
    *) echo "The menu libc uses x86-64 assembly" >&2; exit 2 ;;
esac
out=build/ship-arena
mkdir -p "$out"
export TMPDIR="$PWD/$out"
sh scripts/compiler.sh
build/compiler/luau-compile --binary -O0 -g0 tests/scripts/shop.luau > "$out/shop.luauc"
sdk=../sdk-integratie
common=("${arch[@]}" -O2 -I. -Imenu-link/src-vise -Iluau/VM/include -Iluau/Common/include
        -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" -DLE_BYTECODE_ONLY)
clang "${common[@]}" -std=gnu11 -ffreestanding -fno-builtin -DOL_TEST_RENAME -Ilibc/src \
    -c menu-link/ol_freestanding_luau_libc.c -o "$out/libc.o"
# Redirect the manager and its lua_newstate allocator, not the process libc.
clang "${common[@]}" -Dmalloc=olt_malloc -Dcalloc=olt_calloc -Drealloc=olt_realloc -Dfree=olt_free \
    -c menu-link/src-vise/vise_script_manager.c -o "$out/manager.o"
clang "${common[@]}" -c menu-link/src-vise/vise_lua_bindings.c -o "$out/bindings.o"
clang "${common[@]}" -c "$sdk/src/ps5_vise_host.c" -o "$out/host.o"
clang "${common[@]}" -std=c11 -Wall -Wextra -Werror -c tests/ship_arena.c -o "$out/probe.o"
clang++ "${common[@]}" -std=c++17 -DNDEBUG -fno-exceptions -fno-rtti -fno-threadsafe-statics \
    -DLUA_USE_LONGJMP=1 '-DLUA_API=extern "C"' -DLUAU_NO_GLOBAL_CTORS luau_embed.cpp luau/VM/src/*.cpp \
    "$out"/{libc,manager,bindings,host,probe}.o -lm -o "$out/probe"
"$out/probe" empty
"$out/probe" "$out/shop.luauc"
"$out/probe" "$out/shop.luauc" reserve
