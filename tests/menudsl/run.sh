#!/usr/bin/env bash
# Run from any directory. Pass --db PATH for additional read-only SQLite checks.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=build/menudsl
cc=${CC:-clang}
python3 -B -m unittest discover -s tests/menudsl -v
python3 -B tools/menudsl/generate.py --out "$out" --embed "$out/mdsl_embedded.h" "$@"
python3 -B tools/menudsl/generate.py --menu tests/menudsl/subset.json --out "$out/subset"
python3 -B tools/menudsl/generate.py --menu tests/menudsl/reload.json --out "$out/reload"
python3 -B tools/menudsl/generate.py --menu tests/menudsl/navigation.json --out "$out/navigation"

flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
"$cc" "${flags[@]}" -O2 -ffreestanding -fstack-usage -Wframe-larger-than=512 \
    -c LeonidaMenu/src/menudsl.c -o "$out/runtime.o"
nm -u "$out/runtime.o" > "$out/undefined.txt"
if [[ -s "$out/undefined.txt" ]]; then
    cat "$out/undefined.txt" >&2
    exit 1
fi
cat "$out/runtime.su"
blobs=("$out/menu.bin" "$out/reload/menu.bin")
"$cc" "${flags[@]}" -O2 tests/menudsl/host.c "$out/runtime.o" -o "$out/host"
"$out/host" "${blobs[@]}"
"$cc" "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -fno-omit-frame-pointer tests/menudsl/host.c LeonidaMenu/src/menudsl.c -o "$out/sanitized"
"$out/sanitized" "${blobs[@]}"

src=LeonidaMenu/src
menu_flags=(-std=gnu17 -Wall -Wextra -Werror -I"$src" -I"$out")
for unit in mdsl_runtime mdsl_actions; do
    "$cc" "${menu_flags[@]}" -O2 -ffreestanding -fstack-usage -Wframe-larger-than=512 \
        -c "$src/$unit.c" -o "$out/$unit.o"
    cat "$out/$unit.su"
done
# The production camera table uses ELF sections, not Mach-O sections.
"$cc" "${menu_flags[@]}" '-D__attribute__(x)=' -c "$src/tables/menu_camera.c" -o "$out/camera-table.o"
"$cc" "${menu_flags[@]}" '-D__attribute__(x)=' -c "$src/tables/menu_weapon.c" -o "$out/weapon-table.o"
fixture=(tests/menudsl/integrated.c "$src/weapon_menu.c" "$out/weapon-table.o" "$src/mcp_menu.c" "$src/consumables_menu.c"
         "$src"/{community_presets_menu,community_garage,community_outfit}.c
         "$src/camera_menu.c" "$src/camera_effects.c" "$out/camera-table.o"
         LeonidaMenu/tests/{camera_host,fx_host_stub}.c)
"$cc" "${menu_flags[@]}" -O2 "${fixture[@]}" "$out"/{runtime,mdsl_runtime,mdsl_actions}.o -o "$out/integrated"
"$cc" "${menu_flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -fno-omit-frame-pointer "${fixture[@]}" "$src"/{menudsl,mdsl_runtime,mdsl_actions}.c -o "$out/integrated-san"
for bin in "$out/integrated" "$out/integrated-san"; do
    for mode in file missing timeout corrupt oversize drift stalled overread config owner-spoof notice-spoof; do
        "$bin" "$mode" "$out/menu.bin"
    done
    "$bin" file "$out/navigation/menu.bin"
    for mode in file spoof duplicate redirect predicate; do
        "$bin" "$mode" "$out/subset/menu.bin"
    done
done

loader=LeonidaLoader/source
"$cc" "${menu_flags[@]}" -DTEST_REAL_FS -I"$loader" -O1 -g -fsanitize=address,undefined \
    -fno-sanitize-recover=all "${fixture[@]}" "$src"/{menudsl,mdsl_runtime,mdsl_actions,fs_client,tick_rpc}.c \
    "$loader/bridge.c" -o "$out/bridge-host"
root=$(mktemp -d "$out/fs.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
"$out/bridge-host" "$root" missing
mkdir -p "$root/data/leonida/menu"
cp "$out/menu.bin" "$root/data/leonida/menu/menu.bin"
"$out/bridge-host" "$root" file
