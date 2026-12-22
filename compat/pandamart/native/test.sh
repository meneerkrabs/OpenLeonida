#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
sdk=tools/romp/sdk-integratie
pm=compat/pandamart/native
out=$(mktemp -d "${TMPDIR:-/tmp}/pm-native.XXXXXX")
trap 'rm -rf "$out"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "$@" \
    -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" \
    "$pm/test.c" "$pm/player.c" "$sdk/src/ps5_vise_host.c" \
    "$sdk/src/ps5_vise_backend_openleonida.c" -o "$out/test"
"$out/test"
