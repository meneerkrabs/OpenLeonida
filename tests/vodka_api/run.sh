#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d "${TMPDIR:-/tmp}/vodka-api.XXXXXX")
trap 'rm -rf "$out"' EXIT
python3 compat/vodka/native_ids.py > "$out/vw_native_ids.c"
python3 compat/vodka/features.py > "$out/vw_features.inc"
sdk=tools/romp/sdk-integratie
png=$(pkg-config --cflags --libs libpng)
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -pthread "$@" \
    -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" "$sdk/src/ps5_vise_host.c" \
    -I"$out" -Icompat/vodka -ILeonidaMenu/src tests/vodka_api/fake_*.c \
    tests/vodka_api/test.c tests/vodka_api/shop.c tests/vodka_api/batch.c compat/vodka/*.c \
    "$out/vw_native_ids.c" LeonidaMenu/src/native_call.c $png -lz -lm -o "$out/test"
umask 077
mkdir "$out/mod" "$out/second" "$out/mod/folder"
printf 'unchanged' > "$out/control"
ln -s ../control "$out/mod/link"
ln "$out/control" "$out/mod/hard"
mkfifo "$out/mod/pipe"
ln -s mod "$out/linked"
printf 'value=original\n' > "$out/second/existing.ini"
printf 'interrupted' > "$out/second/.vw-stage"
if [ -n "${PANDAMART_SOURCE:-}" ]; then
    python3 tests/vodka_api/inventory.py "$PANDAMART_SOURCE"
    cp "$PANDAMART_SOURCE/apps/larp/pandamart.ini" "$out/mod/pandamart.ini"
else
    printf '[vehicles]\nunsold_vehicle = 5400\n' > "$out/mod/pandamart.ini"
fi
"$out/test" "$out/mod" "$out/second" "$out/linked"
python3 - "$out/mod/ViceHook-support-1.zip" <<'PY'
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1]) as archive:
    assert archive.namelist() == ["info.txt", "mods.txt"]
    assert archive.testzip() is None
    assert archive.read("info.txt") == b"POSIX loopback\ngame=42\nhook=65536\n"
    assert archive.read("mods.txt") == b"plugins=2\n"
PY
test "$(cat "$out/control")" = unchanged
