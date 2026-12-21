#!/usr/bin/env bash
# Run from any directory. Pass --db PATH for additional read-only SQLite checks.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=build/menudsl
cc=${CC:-clang}
python3 -B -m unittest discover -s tests/menudsl -v
python3 -B tools/menudsl/generate.py --out "$out" "$@"
python3 -B tools/menudsl/generate.py --menu tests/menudsl/reload.json --out "$out/reload"

flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
"$cc" "${flags[@]}" -O2 -ffreestanding -fstack-usage -Wframe-larger-than=512 \
    -c tools/menudsl/menudsl.c -o "$out/runtime.o"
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
    -fno-omit-frame-pointer tests/menudsl/host.c tools/menudsl/menudsl.c -o "$out/sanitized"
"$out/sanitized" "${blobs[@]}"
