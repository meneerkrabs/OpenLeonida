#!/usr/bin/env bash
# Native host: bundled Luau + VISE, real mailbox/loader, isolated files.
set -euo pipefail
cd "$(dirname "$0")/.."
menu=../../LeonidaMenu/src
loader=../../LeonidaLoader/source
vise=../../tools/romp/vise-luau
sdk=../../tools/romp/sdk-integratie/vendor/VISE/sdk/include
cargo build --offline --locked --release --example menu_core --target-dir target
cmake -S "$vise/luau" -B target/luau -DLUAU_BUILD_TESTS=OFF -DLUAU_BUILD_CLI=ON \
    -DLUAU_EXTERN_C=ON -DCMAKE_BUILD_TYPE=Release
cmake --build target/luau --target Luau.Compile.CLI --parallel 4
out=$(mktemp -d "$PWD/target/menu.XXXXXX")
trap 'rm -rf "$out"' EXIT
for src in menu/{host,shop}.c "$menu"/{fs_client,tick_rpc}.c "$loader/bridge.c" "$vise/bindings/src/vise_lua_bindings.c"; do
    "${CC:-clang}" -std=gnu17 -Wall -Werror -Wno-unused-function -O2 "$@" -I"$menu" -I"$loader" \
        -I"$vise/bindings/src" -I"$sdk" -isystem "$vise/luau/VM/include" -c "$src" -o "$out/$(basename "$src").o"
done
"${CXX:-clang++}" "$@" "$out"/*.o target/release/examples/libmenu_core.a \
    target/luau/libLuau.{VM,Common}.a -lm -ldl -pthread -o "$out/host"
target/luau/luau-compile --binary menu/shop.luau > "$out/shop.luauc"
mkdir -p "$out/data/leonida/pandamart"
cp tests/pandamart.ini "$out/full.ini"
cd "$out"
./host
