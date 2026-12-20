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
[ -x "$CC" ] || CC=$PS5_PAYLOAD_SDK/bin/prospero-clang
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
    set -- -std=c11 -O2 -ffreestanding -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror \
        -ffp-contract=off -fvisibility=hidden -fvisibility-nodllstorageclass=keep \
        -ffunction-sections -fdata-sections -Iinclude -Isrc -I"$VISE_INC" src/deck_plugin.c
    obj=build/ps5/deck_plugin.o
    "$CC" "$@" -c -o "$obj"
    bindir=$(dirname "$LLVM_CONFIG")
    nm=$bindir/llvm-nm
    if [ ! -x "$nm" ]; then nm=nm; fi
    "$nm" "$obj" >build/ps5/nm.txt
    "$nm" -u "$obj" >build/ps5/undefined.txt
    undefined=$(awk 'NF { n++ } END { print n+0 }' build/ps5/undefined.txt)

    if [ -x "$bindir/llvm-readelf" ]; then
        "$bindir/llvm-readelf" -Ws "$obj" >build/ps5/symbols.txt
        awk '($5 == "GLOBAL" || $5 == "WEAK") && $6 == "DEFAULT" && $7 != "UND" {
            print $8
        }' build/ps5/symbols.txt >build/ps5/exports.txt
    else
        # nm marks hidden functions T too. Read visibility from the same compiler.
        "$CC" "$@" -S -o build/ps5/deck_plugin.s
        "$nm" -g "$obj" >build/ps5/globals.txt
        awk '
            NR == FNR { if ($1 == ".hidden" || $1 == ".protected") hidden[$2] = 1; next }
            NF >= 3 && !($NF in hidden) { print $NF }
        ' build/ps5/deck_plugin.s build/ps5/globals.txt >build/ps5/exports.txt
    fi

    file "$obj"
    printf 'PS5 object bytes: %d\n' "$(wc -c <"$obj")"
    printf 'PS5 EXPORTS:\n'
    cat build/ps5/exports.txt
    printf 'PS5 UNDEFINED COUNT: %s\n' "$undefined"
    if [ "$undefined" != 0 ]; then
        cat build/ps5/undefined.txt
        return 1
    fi
    awk '
        $1 == "vise_plugin_init" { init++ }
        $1 == "vise_plugin_shutdown" { shutdown++ }
        END { exit !(NR == 2 && init == 1 && shutdown == 1) }
    ' build/ps5/exports.txt
    awk '
        NF < 2 { next }
        {
            kind = $(NF-1)
            name = $NF
            if (kind == "T" && name == "vise_plugin_init") init = 1
            if (kind == "T" && name == "vise_plugin_shutdown") shutdown = 1
            if (kind ~ /^[Uwv]$/) {
                print "Undefined symbol:", name
                bad = 1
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
