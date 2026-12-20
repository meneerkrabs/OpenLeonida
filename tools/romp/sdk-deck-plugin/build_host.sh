#!/bin/sh
set -eu
cd "$(dirname "$0")"

CC=${CC:-clang}
VISE_INC=${VISE_INC:-ref/VISE-sdk/include}
PS5_RUNTIME=${PS5_RUNTIME:-ref/ps5-runtime}
mkdir -p build/tmp
TMPDIR=$(pwd)/build/tmp
export TMPDIR

build_pass() {
    suffix=$1
    shift
    strict='-Wpedantic -Wshadow -Wstrict-prototypes -Werror -fvisibility=hidden'
    set -- -std=c11 -Wall -Wextra -ffp-contract=off -I"$VISE_INC" -I"$PS5_RUNTIME/include" "$@"
    "$CC" "$@" $strict -Iinclude -Isrc -c src/deck_plugin.c -o "build/deck_plugin$suffix.o"
    "$CC" "$@" -c "$PS5_RUNTIME/src/ps5_vise_host.c" -o "build/ps5_vise_host$suffix.o"
    "$CC" "$@" $strict -Iinclude -Isrc -c tests/host_test.c -o "build/host_test$suffix.o"
    "$CC" "$@" "build/deck_plugin$suffix.o" "build/ps5_vise_host$suffix.o" \
        "build/host_test$suffix.o" -o "build/host_test$suffix"
    "./build/host_test$suffix"
}

probe() {
    "$CC" -std=c11 -ffp-contract=off "$@" build/san_probe.c -o build/san_probe >build/san_probe.log 2>&1
}

run_builds() {
    build_pass '' -O2
    printf 'int main(void) { return 0; }\n' >build/san_probe.c
    set -- -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined
    if ! probe "$@"; then
        echo 'SANITIZER PASS SKIPPED: compiler could not build the ASan/UBSan probe'
        cat build/san_probe.log
        return 0
    fi
    if probe "$@" -fsanitize=float-cast-overflow; then
        set -- "$@" -fsanitize=float-cast-overflow
    fi
    printf 'Sanitizer flags: %s\n' "$*"
    build_pass _san "$@"
    echo 'SANITIZER PASS OK'
}

# Capture the subshell status before printing the log.
set +e
(
    set -e
    run_builds
) >build/host_run.log 2>&1
rc=$?
set -e
cat build/host_run.log
exit "$rc"
