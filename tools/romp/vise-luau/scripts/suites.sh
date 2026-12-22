#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tmp build/vm
export TMPDIR="$PWD/build/tmp" CLANG_MODULE_CACHE_PATH="$PWD/build/tmp/cache" PYTHONDONTWRITEBYTECODE=1
total=0
run() {
    echo "RUN $*"
    "$@"
    total=$((total+1))
}
run python3 scripts/shop_catalog.py --check
sh scripts/compiler.sh
make -f VM.mk -j8
for file in tests/scripts/*.luau tests/shop_test.luau; do
    dest=build/vm/$(basename "$file")c
    # The shop uses fewer Luau allocator size classes without optimization/debug info.
    if test "$file" = tests/scripts/shop.luau; then
        build/compiler/luau-compile --binary -O0 -g0 "$file" > "$dest"
    else
        build/compiler/luau-compile --binary "$file" > "$dest"
    fi
    test "$(od -An -tu1 -N1 "$dest" | tr -d ' ')" = 14
done
run build/vm/host_test
sdk=../sdk-integratie
glue=../menu-vise-integratie
menu=../../../LeonidaMenu
clang -std=gnu17 -O2 -Wall -Wextra -Werror -ffp-contract=off -I"$glue/LeonidaMenu/src" -I"$menu/src" \
    -I../sdk-deck-plugin/include -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" "$glue/tests/glue_host_test.c" \
    "$sdk"/src/{ps5_vise_host,ps5_vise_backend_openleonida}.c ../sdk-deck-plugin/src/deck_plugin.c -o build/glue
run build/glue
run python3 tests/test_glue_status.py
mkdir -p build/sdk
cp -R "$sdk"/{Makefile.integration,src,include,tests,vendor,data,tools} build/sdk/
(
    cd build/sdk
    python3 tools/gen_native_table.py --tsv data/native_table.tsv --out generated.c
    if ! cmp -s generated.c src/ol_native_table_data.c; then
        cmp <(tail -n +2 generated.c) <(tail -n +2 src/ol_native_table_data.c)
        echo "SDK host copy only: updating TSV checksum comment"
        mv generated.c src/ol_native_table_data.c
    fi
)
run make -C build/sdk -f Makefile.integration MENU_SRC="$PWD/$menu" host
run python3 build/sdk/tests/generator_test.py
flags="-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror -I. -Ibindings/src -Iloader/src -I$sdk/include -I$sdk/vendor/VISE/sdk/include -isystem luau/VM/include -isystem luau/Compiler/include"
libs=(build/compiler/libLuau.{VM,Compiler,Ast,Bytecode,Common}.a)
for mode in normal san; do
    out=build/$mode
    mkdir -p "$out"
    opts="-O2"
    if test "$mode" = san; then
        opts="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    clang $flags $opts -I"$menu/src" -I../../../LeonidaLoader/source tests/test_vise_log.c -o "$out/vise_log"
    run "$out/vise_log"
    clang $flags $opts -c bindings/src/vise_lua_bindings.c -o "$out/bindings.o"
    clang++ -std=c++17 -Iluau/Compiler/include $opts -c loader/src/compile.cpp -o "$out/compile.o"
    clang++ -std=c++17 -I. -isystem luau/VM/include -isystem luau/Common/include -DLUA_USE_LONGJMP=1 '-DLUA_API=extern "C"' -DLE_BYTECODE_ONLY -Wall -Wextra -Werror $opts -c luau_embed.cpp -o "$out/embed.o"
    clang $flags $opts -c loader/src/vise_script_manager.c -o "$out/manager.o"
    clang $flags $opts -c "$sdk/src/ps5_vise_host.c" -o "$out/host.o"
    clang $flags $opts ../runtime/tests/host_test.c "$out/host.o" -o "$out/runtime"
    run "$out/runtime"
    clang $flags $opts -c tests/host_fixture.c -o "$out/fixture.o"
    clang++ $opts "$out"/{manager,bindings,host,fixture,embed}.o build/vm/VM/src/*.o -o "$out/fixture"
    run "$out/fixture"
    # Use the menu manager's incremental GC during full-catalogue navigation.
    clang $flags $opts -c menu-link/src-vise/vise_script_manager.c -o "$out/menu_manager.o"
    clang $flags $opts -c tests/shop_fixture.c -o "$out/shop_fixture.o"
    clang++ $opts "$out"/{menu_manager,bindings,host,shop_fixture,embed}.o build/vm/VM/src/*.o -o "$out/shop_fixture"
    run "$out/shop_fixture"
    for test in test_luau_host table_stub_test extended smoke api_test manager_test members; do
        src=bindings/tests/$test.c
        if test "$test" = manager_test; then src=loader/tests/test.c; fi
        clang $flags $opts -c "$src" -o "$out/$test.o"
        clang++ $opts "$out"/{manager,compile,bindings,host,embed}.o "$out/$test.o" "${libs[@]}" -o "$out/$test"
        cd bindings
        if test "$test" = members; then
            run "../$out/$test" > "../$out/names.log"
            count=$(grep '^vise\.' "../$out/names.log" | sort -u | wc -l)
            echo "Registered names $count"
            test "$count" -eq 254
        else
            run "../$out/$test"
        fi
        cd ..
    done
done
echo "PASS $total host test commands (SDK host counted as one)"
