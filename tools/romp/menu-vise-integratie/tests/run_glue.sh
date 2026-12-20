#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/tmp
export TMPDIR="$PWD/build/tmp"
sdk=../sdk-integratie
deck=../deck-plugin
${CC:-clang} -std=gnu17 -O2 -Wall -Wextra -Werror -ffp-contract=off \
    -ILeonidaMenu/src -I../../LeonidaMenu/src -I"$deck/include" \
    -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" \
    tests/glue_host_test.c "$sdk/src/ps5_vise_host.c" \
    "$sdk/src/ps5_vise_backend_openleonida.c" "$deck/src/deck_plugin.c" \
    -o build/glue_host_test
./build/glue_host_test
