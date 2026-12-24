#!/usr/bin/env bash
# Native host: bundled Luau + VISE, real mailbox/loader, isolated files.
set -euo pipefail
cd "$(dirname "$0")/.."
menu=../../LeonidaMenu/src
loader=../../LeonidaLoader/source
vise=../../tools/romp/vise-luau
sdk=../../tools/romp/sdk-integratie
cargo build --offline --locked --release --example menu_core --target-dir target
out=$(mktemp -d "$PWD/target/menu.XXXXXX")
trap 'rm -rf "$out"' EXIT
bash menu/embed.sh "$out"
target/luau/luau-compile --binary -O0 -g0 menu/foreign.luau > "$out/foreign.luauc"
python3 -B ../../tools/menudsl/generate.py --pandamart --out "$out" --embed "$out/mdsl_embedded.h"
link="$vise/menu-link/src-vise"
for src in menu/{host,shop}.c "$loader/bridge.c" "$sdk/src/ps5_vise_host.c" \
    "$link"/{vise_lua_bindings,vise_script_manager}.c ../../tests/menudsl/integrated.c \
    "$menu"/{fs_client,tick_rpc,mdsl_runtime,menudsl,mdsl_actions,mcp_menu,weapon_menu,consumables_menu}.c \
    "$menu"/{community_presets_menu,community_garage,community_outfit,camera_menu,camera_effects}.c \
    "$menu"/tables/menu_{camera,weapon}.c ../../LeonidaMenu/tests/{camera_host,fx_host_stub}.c; do
    flags=(-DOL_PANDAMART)
    case $src in
        */vise_script_manager.c) flags+=(-Drealloc=pm_test_realloc -Dvise_lua_bindings_tick=pm_test_tick) ;;
        */tables/*) flags+=('-D__attribute__(x)=') ;;
        */integrated.c) flags+=(-DTEST_REAL_FS -Dmain=mdsl_release_fixture) ;;
    esac
    "${CC:-clang}" -std=gnu17 -Wall -Werror -Wno-unused-function -O2 "$@" "${flags[@]}" \
        -I"$menu" -I"$loader" -Imenu -I"$out" -I"$vise" -I"$link" -I"$sdk/include" \
        -I"$sdk/vendor/VISE/sdk/include" -isystem "$vise/luau/VM/include" -c "$src" -o "$out/$(basename "$src").o"
done
"${CXX:-clang++}" -std=c++17 -O2 "$@" -I"$vise/luau/VM/include" -I"$vise/luau/Common/include" \
    '-DLUA_API=extern "C"' -DLE_BYTECODE_ONLY -c "$vise/luau_embed.cpp" -o "$out/embed.o"
"${CXX:-clang++}" "$@" "$out"/*.o target/release/examples/libmenu_core.a \
    target/luau/libLuau.{VM,Common}.a -lm -ldl -pthread -o "$out/host"
mkdir -p "$out/data/leonida/pandamart"
cp tests/pandamart.ini "$out/full.ini"
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror "$@" -Imenu \
    menu/ship_stationary.c menu/ship_stationary_test.c -o "$out/ship_stationary_test"
"$out/ship_stationary_test"
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror "$@" -Imenu -I../../LeonidaMenu/src \
    -DOL_VISE menu/ship_stationary.c menu/ship_stationary_game.c menu/ship_stationary_game_test.c \
    -o "$out/ship_stationary_gate_test"
"$out/ship_stationary_gate_test"
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror "$@" -Imenu -I../../LeonidaMenu/src \
    -DSS_HOST_PLATE_FAKE menu/ship_stationary.c menu/ship_stationary_game.c menu/ship_stationary_game_test.c \
    -o "$out/ship_stationary_game_test"
"$out/ship_stationary_game_test"
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror "$@" -Imenu \
    menu/ship_creator.c menu/ship_creator_test.c -o "$out/ship_creator_test"
"$out/ship_creator_test"
cd "$out"
./host
