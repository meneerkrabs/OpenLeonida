#!/bin/sh
set -eu
cd "$(dirname "$0")"
CC=${CC:-cc}
if [ -z "${VISE_INCLUDE:-}" ]; then
    VISE_INCLUDE=../VISE/sdk/include
    [ -d "$VISE_INCLUDE" ] || VISE_INCLUDE=vendor/VISE/sdk/include
fi
mkdir -p build
export TMPDIR="$PWD/build"

build_test() {
    output=$1
    shift
    "$CC" -std=c11 -Wall -Wextra -Wpedantic -Werror "$@" -I"$VISE_INCLUDE" -Iinclude \
        src/ps5_vise_host.c src/ps5_vise_backend_openleonida.c tests/host_test.c -o "$output"
    "$output"
}

build_test build/host_test -O2
if [ "${SAN:-1}" != 0 ]; then
    build_test build/host_test_san -fsanitize=address,undefined -fno-sanitize-recover=all -O1 -g
fi
