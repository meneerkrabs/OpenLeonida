#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d "${TMPDIR:-/tmp}/vodka-api.XXXXXX")
trap 'rm -rf "$out"' EXIT
python3 compat/vodka/native_ids.py > "$out/vw_native_ids.c"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -pthread "$@" \
    -Icompat/vodka -ILeonidaMenu/src tests/vodka_api/fake_mod.c \
    tests/vodka_api/test.c compat/vodka/host.c compat/vodka/input.c compat/vodka/storage.c \
    "$out/vw_native_ids.c" LeonidaMenu/src/native_call.c \
    -o "$out/test"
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
test "$(cat "$out/control")" = unchanged
