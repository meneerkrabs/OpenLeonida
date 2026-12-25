#!/bin/bash
# VISE-Luau keten offline herbouwen: menu-ELF (VISE=1, 251 bindings), loader (NOPATCH/LOCKHOOK) en blobcontrole.
# Geen consolecontact. Zie README.md in deze map voor de volgorde en de verwachte hashes.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
VISE_ROOT=$(cd "$HERE/.." && pwd)
REPO_ROOT=$(cd "$VISE_ROOT/../../.." && pwd)
WORK=${WORK:-$HERE/work}
LEONIDA_ROOT=${LEONIDA_ROOT:-$REPO_ROOT}
PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk-install}
PS5_BRON_SDK=${PS5_BRON_SDK:-$HOME/ps5-payload-sdk}
LLVM_BIN=${LLVM_BIN:-/opt/homebrew/opt/llvm@22/bin}
LLVM_CONFIG=${LLVM_CONFIG:-$LLVM_BIN/llvm-config}
LLVM_CXX_INC=${LLVM_CXX_INC:-/opt/homebrew/opt/llvm@22/include/c++/v1}
export PS5_PAYLOAD_SDK LLVM_CONFIG
# Bepaal de __DATE__/__TIME__-stempel (ol_build_stamp in globals.c) voor de 8b2a888-build: 2026-12-21 12:43:40 UTC.
# Zonder vaste SOURCE_DATE_EPOCH krijgt elke herbouw een eigen stempel en dus een andere sha bij dezelfde grootte.
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1797857020}

[ -d "$LEONIDA_ROOT/LeonidaMenu" ] && [ -d "$LEONIDA_ROOT/LeonidaLoader" ] || {
    echo "LEONIDA_ROOT zonder LeonidaMenu/LeonidaLoader: $LEONIDA_ROOT" >&2; exit 1; }
[ -x "$LLVM_CONFIG" ] || { echo "llvm-config ontbreekt: $LLVM_CONFIG" >&2; exit 1; }
if [ -x "$PS5_PAYLOAD_SDK/bin/prospero-clang" ]; then SDK_BIN="$PS5_PAYLOAD_SDK/bin"; else SDK_BIN="$PS5_PAYLOAD_SDK/host/bin"; fi
PROSPERO="$SDK_BIN/prospero-clang"
PROSPEROXX="$SDK_BIN/prospero-clang++"
[ -x "$PROSPERO" ] || { echo "prospero-clang ontbreekt: $PROSPERO" >&2; exit 1; }
[ -x "$PROSPEROXX" ] || { echo "prospero-clang++ ontbreekt: $PROSPEROXX" >&2; exit 1; }
LLVM_AR="$SDK_BIN/llvm-ar"; [ -x "$LLVM_AR" ] || LLVM_AR="$LLVM_BIN/llvm-ar"
[ -x "$LLVM_AR" ] || { echo "llvm-ar ontbreekt" >&2; exit 1; }

case "$WORK" in ""|/) echo "ongeldige WORK: $WORK" >&2; exit 1;; esac
rm -rf "$WORK"
mkdir -p "$WORK"

echo "[1/6] bronboom kopieren: $LEONIDA_ROOT"
cp -R "$LEONIDA_ROOT/LeonidaMenu" "$WORK/LeonidaMenu"
cp -R "$LEONIDA_ROOT/LeonidaLoader" "$WORK/LeonidaLoader"
rm -rf "$WORK/LeonidaMenu/build" "$WORK/LeonidaMenu/LeonidaMenu.elf" "$WORK/LeonidaLoader/build" "$WORK/LeonidaLoader/LeonidaLoader.elf"

# De levende menu-Makefile (openleonida-mcp) heeft de PADTICK/TICKDIV/VISE-vlaggen; de repo-kopie op 8b2a888 niet.
if ! grep -q 'PADTICK' "$WORK/LeonidaMenu/Makefile"; then
    LIVING_MENU_MAKEFILE=${LIVING_MENU_MAKEFILE:-$HOME/projects/openleonida-mcp/LeonidaMenu/Makefile}
    [ -f "$LIVING_MENU_MAKEFILE" ] || { echo "levende menu-Makefile ontbreekt: $LIVING_MENU_MAKEFILE" >&2; exit 1; }
    cp "$LIVING_MENU_MAKEFILE" "$WORK/LeonidaMenu/Makefile"
fi

echo "[2/6] patches toepassen (loader-Makefile-delta en menu-vise)"
if grep -q 'OL_NO_PPID_PATCH' "$WORK/LeonidaLoader/Makefile"; then
    echo "  loader-makefile.patch: al aanwezig in bron-Makefile, overgeslagen"
else
    ( cd "$WORK" && patch -p1 < "$HERE/loader-makefile.patch" )
fi
if grep -q '^ifneq ($(VISE),)' "$WORK/LeonidaMenu/Makefile"; then
    echo "  menu-vise.patch: VISE-regel al aanwezig, overgeslagen"
else
    ( cd "$WORK" && patch -p1 < "$VISE_ROOT/menu-link/patches/menu-vise.patch" )
fi

echo "[3/6] vendor/vise-objecten uit de bronnen in de repo"
VISE_DIR="$WORK/LeonidaMenu/vendor/vise"
mkdir -p "$VISE_DIR/include" "$VISE_DIR/luau" "$VISE_DIR/lib" "$WORK/vm-obj"
SDK="$REPO_ROOT/tools/romp/sdk-integratie"
DECK="$REPO_ROOT/tools/romp/sdk-deck-plugin"
cp "$SDK/include/ol_action_native.h" "$SDK/include/ol_vise_glue.h" "$SDK/include/ps5_vise_backend_openleonida.h" "$SDK/include/ps5_vise_host.h" "$VISE_DIR/include/"
cp "$DECK/include/deck_plugin.h" "$VISE_DIR/include/"
cp "$SDK/vendor/VISE/sdk/include/"*.h "$SDK/vendor/VISE/sdk/include/"*.hpp "$VISE_DIR/include/"
cp "$VISE_ROOT/luau/VM/include/lua.h" "$VISE_ROOT/luau/VM/include/luaconf.h" "$VISE_ROOT/luau/VM/include/lualib.h" "$VISE_DIR/luau/"
cp "$VISE_ROOT/luau/Common/include/Luau/Common.h" "$VISE_ROOT/luau/Common/include/Luau/DenseHash.h" \
   "$VISE_ROOT/luau/Common/include/Luau/ExperimentalFlags.h" "$VISE_ROOT/luau/Common/include/Luau/HashUtil.h" \
   "$VISE_ROOT/luau/Common/include/Luau/InsertionOrderedMap.h" "$VISE_ROOT/luau/Common/include/Luau/ScopedSeenSet.h" \
   "$VISE_ROOT/luau/Common/include/Luau/SmallVector.h" "$VISE_ROOT/luau/Common/include/Luau/StringUtils.h" \
   "$VISE_ROOT/luau/Common/include/Luau/TimeTrace.h" "$VISE_ROOT/luau/Common/include/Luau/Variant.h" \
   "$VISE_ROOT/luau/Common/include/Luau/VecDeque.h" "$VISE_ROOT/luau/Common/include/Luau/Bytecode.h" \
   "$VISE_ROOT/luau/Common/include/Luau/BytecodeUtils.h" "$VISE_ROOT/luau/Common/include/Luau/BytecodeWire.h" "$VISE_DIR/luau/"
cp "$VISE_ROOT/luau_embed.h" "$VISE_DIR/luau/"

STRICT=(-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror -ffp-contract=off)
PS5C=(-O2 -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -fvisibility-nodllstorageclass=keep)
if [ ! -f "$PS5_PAYLOAD_SDK/target/include/string.h" ]; then PS5C+=(-isystem "$PS5_PAYLOAD_SDK/include/freebsd"); fi
"$PROSPERO" "${STRICT[@]}" -I"$SDK/include" -I"$SDK/src" -I"$SDK/vendor/VISE/sdk/include" "${PS5C[@]}" -c "$SDK/src/ps5_vise_host.c" -o "$VISE_DIR/ps5_vise_host.o"
"$PROSPERO" "${STRICT[@]}" -I"$SDK/include" -I"$SDK/src" -I"$SDK/vendor/VISE/sdk/include" "${PS5C[@]}" -c "$SDK/src/ps5_vise_backend_openleonida.c" -o "$VISE_DIR/ps5_vise_backend_openleonida.o"
# deck_plugin.o is in de eindbouw met de bronboom-SDK (host/bin/prospero-clang, clang 23.1.3) gebouwd; dat geeft exact sha 6687b19f...
PROSPERO_DECK="$PS5_BRON_SDK/host/bin/prospero-clang"
if [ ! -x "$PROSPERO_DECK" ]; then
    echo "let op: $PROSPERO_DECK ontbreekt; deck_plugin.o met $PROSPERO gebouwd (sha kan afwijken)" >&2
    PROSPERO_DECK="$PROSPERO"
fi
( cd "$DECK" && "$PROSPERO_DECK" -std=c11 -O2 -ffreestanding -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror -ffp-contract=off -fvisibility=hidden -fvisibility-nodllstorageclass=keep -ffunction-sections -fdata-sections -Iinclude -Isrc -I"$SDK/vendor/VISE/sdk/include" -c src/deck_plugin.c -o "$VISE_DIR/deck_plugin.o" )

VMXX=(-isystem "$LLVM_CXX_INC" -include "$HERE/ps5_libcpp_config.h" -std=c++17 -Os -DNDEBUG -fPIC -fno-math-errno -fno-exceptions -fno-rtti -fno-threadsafe-statics -DLUAU_NO_GLOBAL_CTORS -DLUA_USE_LONGJMP=1 '-DLUA_API=extern "C"' -DLE_BYTECODE_ONLY)
SOURCES=$(awk '/^target_sources\(Luau\.VM PRIVATE/{active=1} /^\)/{active=0} active && /\.cpp$/{print $1}' "$VISE_ROOT/luau/Sources.cmake")
[ -n "$SOURCES" ] || { echo "geen Luau VM-bronnen in Sources.cmake" >&2; exit 1; }
vm_objs=()
for src in $SOURCES; do
    base=$(basename "$src" .cpp)
    "$PROSPEROXX" "${VMXX[@]}" -I"$VISE_ROOT" -I"$VISE_ROOT/luau/VM/include" -I"$VISE_ROOT/luau/Common/include" -MMD -MP -c "$VISE_ROOT/luau/$src" -o "$WORK/vm-obj/$base.o"
    vm_objs+=("$base.o")
done
"$PROSPEROXX" "${VMXX[@]}" -I"$VISE_ROOT" -I"$VISE_ROOT/luau/VM/include" -I"$VISE_ROOT/luau/Common/include" -MMD -MP -c "$VISE_ROOT/luau_embed.cpp" -o "$VISE_DIR/lib/luau_embed.o"
( cd "$WORK/vm-obj" && rm -f "$VISE_DIR/lib/libluau_vm.a.tmp" && "$LLVM_AR" rcs "$VISE_DIR/lib/libluau_vm.a.tmp" "${vm_objs[@]}" && mv "$VISE_DIR/lib/libluau_vm.a.tmp" "$VISE_DIR/lib/libluau_vm.a" )

echo "[4/6] menu-link: src-vise en freestanding libc-shim"
mkdir -p "$WORK/LeonidaMenu/src/vise"
cp "$VISE_ROOT/menu-link/src-vise/"* "$WORK/LeonidaMenu/src/vise/"
cp "$VISE_ROOT/libc/src/ol_freestanding_luau_libc.c" "$WORK/LeonidaMenu/src/"

# Only this integration build opts in. Generate from the same reviewed source as the host gate.
# The optional offline test-shop build adds two non-parity rows. A plain
# build keeps its original dependency set, wire image and release pins.
shop_flags=()
shop_make=()
if [[ ${PANDAMART:-0} == 1 ]]; then
    pm="$REPO_ROOT/compat/pandamart"
    LLVM_BIN="$LLVM_BIN" bash "$pm/build.sh"
    cp "$pm/target/x86_64-unknown-none/release/examples/libmenu_core.a" "$VISE_DIR/lib/"
    cp "$pm/menu/"shop.{h,c} "$WORK/LeonidaMenu/src/vise/"
    cp "$pm/menu/"{ship_stationary,ship_stationary_game,fallback_board}.{h,c} "$WORK/LeonidaMenu/src/vise/"
    bash "$pm/menu/embed.sh" "$WORK/LeonidaMenu/src/vise"
    shop_flags=(--pandamart)
    shop_make=(-f Makefile -f "$pm/menu/pandamart.mk")
fi
python3 -B "$LEONIDA_ROOT/tools/menudsl/generate.py" ${shop_flags[@]+"${shop_flags[@]}"} --out "$WORK/mdsl" \
    --embed "$WORK/LeonidaMenu/src/mdsl_embedded.h"

echo "[5/6] menu-ELF en loader bouwen"
# Menu en loader krijgen elk hun eigen __TIME__ uit de 8b2a888-bouw: menu 12:43:40, loader 12:43:46 (UTC-rendering via SOURCE_DATE_EPOCH).
( cd "$WORK/LeonidaMenu" && SOURCE_DATE_EPOCH=${MENU_SOURCE_DATE_EPOCH:-1797857020} make -j8 ${shop_make[@]+"${shop_make[@]}"} PADTICK=1 TICKDIV=10 VISE=1 PS5SDK="$PS5_PAYLOAD_SDK" )
# De loader-build-id is bij lld standaard willekeurig (uuid); vastzetten op de noot van de 8b2a888-loader (--build-id=0x...) maakt de sha reproduceerbaar.
( cd "$WORK/LeonidaLoader" && SOURCE_DATE_EPOCH=${LOADER_SOURCE_DATE_EPOCH:-1797857026} make -j8 NOPATCH=1 LOCKHOOK=1 CC="$PROSPERO -Wl,--build-id=0x6de7b0b8ad1f1df3a3f7fdd66858ca0a" MENU_ELF="$WORK/LeonidaMenu/LeonidaMenu.elf" LEONIDA_SRC="$WORK/LeonidaMenu/src" )

echo "[6/6] startupcontrole, blobcontrole en verificatie"
python3 "$HERE/check_no_ctors.py" "$WORK/LeonidaMenu/LeonidaMenu.elf" "$WORK/LeonidaLoader/LeonidaLoader.elf"
python3 - "$WORK" <<'PY'
from pathlib import Path
import sys
work = Path(sys.argv[1])
blob = (work / "mdsl/menu.bin").read_bytes()
image = (work / "LeonidaMenu/LeonidaMenu.elf").read_bytes()
if image.count(blob) != 1 or b"/data/leonida/menu/menu.bin\x00" not in image:
    raise SystemExit("MDSL: missing or duplicate fallback, or missing file-service path")
print(f"MDSL: {len(blob)} bytes embedded, file-service path present")
shop = work / "LeonidaMenu/src/vise/pm_bytecode.h"
if shop.is_file():
    code = bytes.fromhex(shop.read_text().replace("0x", "").replace(",", " "))
    if image.count(code) != 1 or b"/data/leonida/pandamart/test-state.bin\x00" not in image:
        raise SystemExit("PandaMart: missing built-in script or file-service path")
    print(f"PandaMart: {len(code)} bytecode bytes embedded")
# Match the loader's 16 KiB PT_LOAD rounding, for both build variants.
# Ceiling from the installed 0505f4c control on 22 Dec: mapped 0x2f8000, 0x388000 with the 576 KiB heap.
# The 3910fc0 candidate mapped 0x2fc000 (0x38c000 with heap) and failed the control-page allocation.
from struct import unpack_from
phoff, = unpack_from("<Q", image, 32)
stride, count = unpack_from("<HH", image, 54)
segments = (unpack_from("<IIQQQQQQ", image, phoff + i * stride) for i in range(count))
end = max(p[3] + p[6] for p in segments if p[0] == 1)
mapped = (end + 0x3fff) & ~0x3fff
with_heap = mapped + 576 * 1024
print(f"Menu budget: {mapped:#x} mapped, {with_heap:#x} with 576 KiB heap")
if mapped > 0x2f8000 or with_heap > 0x388000:
    raise SystemExit(f"Menu budget exceeded: mapped {mapped:#x} (limit 0x2f8000), "
                     f"image + 576 KiB heap {with_heap:#x} (limit 0x388000)")
PY
MENU_SHA=a267ae1ed5af4c024c3bb8b6d3af7ac888bc00b1ab243c5b3e43a767e3ed73df
LOADER_SHA=210c404600218d4686d2d9b2afa88a63761810901502720a536bba1f2c32e232
if [[ ${PANDAMART:-0} == 1 ]]; then
    MENU_SHA=3aacc30d0bbf6df65ce93a88fd08d4adf82bfbbb654179062f615ce39dc6057a
    LOADER_SHA=e17cc1315369101b9e86c525f04391a227348407c4305bfd9c929ba833b45ad8
fi
menu_sha=$(shasum -a 256 "$WORK/LeonidaMenu/LeonidaMenu.elf" | awk '{print $1}')
loader_sha=$(shasum -a 256 "$WORK/LeonidaLoader/LeonidaLoader.elf" | awk '{print $1}')
echo "menu:   $(wc -c < "$WORK/LeonidaMenu/LeonidaMenu.elf" | tr -d ' ') bytes sha256 $menu_sha"
echo "loader: $(wc -c < "$WORK/LeonidaLoader/LeonidaLoader.elf" | tr -d ' ') bytes sha256 $loader_sha"
[ "$menu_sha" = "$MENU_SHA" ] || { echo "menu-sha wijkt af (verwacht $MENU_SHA)" >&2; exit 1; }
[ "$loader_sha" = "$LOADER_SHA" ] || { echo "loader-sha wijkt af (verwacht $LOADER_SHA)" >&2; exit 1; }
# Alleen na beide SHA-pins een manifest publiceren. Offline preflight vóór uitgifte:
guard=(python3 "$REPO_ROOT/tools/check_loader_blob.py" --loader "$WORK/LeonidaLoader/LeonidaLoader.elf"
       --menu "$WORK/LeonidaMenu/LeonidaMenu.elf" --header "$WORK/LeonidaLoader/build/menu_syms.h")
"${guard[@]}" --write-manifest "$WORK/build-manifest.json"
"${guard[@]}" --verify-manifest "$WORK/build-manifest.json"
echo "OK: herbouw komt byte-identiek terug"
