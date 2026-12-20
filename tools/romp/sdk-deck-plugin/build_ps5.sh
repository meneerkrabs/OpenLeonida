#!/bin/sh
set -eu
cd "$(dirname "$0")"

PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk}
VISE_INC=${VISE_INC:-ref/VISE-sdk/include}
LLVM_CONFIG=${LLVM_CONFIG:-/opt/homebrew/opt/llvm@22/bin/llvm-config}
if [ ! -x "$LLVM_CONFIG" ]; then
    LLVM_CONFIG=
    for version in 30 29 28 27 26 25 24 23 22 21 20 19 18 17 16 15 14 13 12 11 10; do
        if command -v "llvm-config-$version" >/dev/null 2>&1; then
            LLVM_CONFIG=$(command -v "llvm-config-$version")
            break
        fi
    done
fi
CC=$PS5_PAYLOAD_SDK/host/bin/prospero-clang
mkdir -p build/ps5 build/tmp
TMPDIR=$(pwd)/build/tmp
export PS5_PAYLOAD_SDK LLVM_CONFIG TMPDIR

run_build() {
    if [ ! -x "$CC" ]; then
        printf 'PS5 compiler missing: %s\n' "$CC" >&2
        return 1
    fi
    if [ ! -x "$LLVM_CONFIG" ]; then
        printf 'llvm-config missing: %s\n' "$LLVM_CONFIG" >&2
        return 1
    fi
    # Preserve the C visibility attributes despite the SDK wrapper default.
    "$CC" -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror \
        -ffp-contract=off -fvisibility=hidden -fvisibility-nodllstorageclass=keep \
        -ffunction-sections -fdata-sections -Iinclude -Isrc -I"$VISE_INC" \
        -c src/deck_plugin.c -o build/ps5/deck_plugin.o
    file build/ps5/deck_plugin.o
    bytes=$(wc -c <build/ps5/deck_plugin.o)
    printf 'PS5 object bytes: %s\n' "$bytes"
    /usr/bin/nm build/ps5/deck_plugin.o >build/ps5/nm.txt
    cat build/ps5/nm.txt
    awk '
        NF < 2 { next }
        {
            kind = $(NF-1)
            name = $NF
            if (kind == "T" && name == "vise_plugin_init") init = 1
            if (kind == "T" && name == "vise_plugin_shutdown") shutdown = 1
            if (kind ~ /^[Uwv]$/) {
                print "Undefined symbol:", name
                if (name !~ /^(memcpy|memset|memmove)$/) bad = 1
            }
            if (name ~ /^_*(sqrt|floor|ceil|round|lround|fabs|fmod|pow|sin|cos)/ ||
                name ~ /^_*(v?[fs]?n?printf|v?[fs]?scanf|puts|putchar|perror|stdin|stderr|stdout)/ ||
                name ~ /^_*f(open|close|read|write|puts|putc|gets|getc|seek|tell|flush|error|eof)/) {
                print "Forbidden library symbol:", name
                bad = 1
            }
        }
        END {
            if (!init || !shutdown) print "Missing VISE entry or shutdown text symbol"
            exit (bad || !init || !shutdown)
        }
    ' build/ps5/nm.txt
    printf 'PS5 SYMBOL CHECK OK\n'
}

set +e
(
    set -e
    run_build
) >build/ps5_build.log 2>&1
rc=$?
set -e
cat build/ps5_build.log
exit "$rc"
