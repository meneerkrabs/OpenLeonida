#!/bin/sh
set -eu
cd "$(dirname "$0")"
PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk}
# Bronboom: <sdk>/host/bin. Geinstalleerde SDK (make install): <sdk>/bin.
SDK_BIN="$PS5_PAYLOAD_SDK/host/bin"
[ -x "$SDK_BIN/prospero-clang" ] || SDK_BIN="$PS5_PAYLOAD_SDK/bin"
CC="$SDK_BIN/prospero-clang"
NM="$SDK_BIN/llvm-nm"
if [ ! -x "$CC" ] || [ ! -x "$NM" ]; then
    echo "FAIL: prospero-clang of llvm-nm niet gevonden onder $PS5_PAYLOAD_SDK" >&2
    exit 1
fi
if [ -z "${VISE_INCLUDE:-}" ]; then
    VISE_INCLUDE=../VISE/sdk/include
    [ -d "$VISE_INCLUDE" ] || VISE_INCLUDE=vendor/VISE/sdk/include
fi
mkdir -p build/ps5
export TMPDIR="$PWD/build/ps5" LC_ALL=C

# prospero-clang zoekt de libc-headers in <map boven zijn bin>/target/include. In de
# SDK-bronboom (host/target) ontbreekt die map zonder make install: neem dan
# include/freebsd van dezelfde SDK mee.
set -- -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I"$VISE_INCLUDE" -Iinclude
if [ ! -f "$SDK_BIN/../target/include/string.h" ] &&
   [ -f "$PS5_PAYLOAD_SDK/include/freebsd/string.h" ]; then
    set -- "$@" -isystem "$PS5_PAYLOAD_SDK/include/freebsd"
fi

for name in ps5_vise_backend_openleonida ps5_vise_host; do
    obj="build/ps5/$name.o"
    "$CC" "$@" -c "src/$name.c" -o "$obj"
    kind=$(file -b "$obj")
    size=$(wc -c < "$obj")
    printf '%s (%d bytes)\n%s\n' "$obj" "$size" "$kind"
    case "$kind" in
        *"ELF 64-bit"*"relocatable"*"x86-64"*) ;;
        *) echo "FAIL: verkeerd objecttype voor $obj" >&2; exit 1 ;;
    esac
    symbols=$("$NM" -g "$obj")
    printf '%s\n' "$symbols" | awk '$(NF-1) ~ /^[TDRU]$/ {print $(NF-1), $NF}'
    if [ "$name" = ps5_vise_backend_openleonida ]; then
        printf '%s\n' "$symbols" | awk '
            BEGIN {
                required["ps5_ol_backend_init"] = 1
                required["ps5_ol_backend_base"] = 1
                required["ps5_ol_backend_stats"] = 1
                required["ps5_ol_backend_is_menu_open"] = 1
                required["ps5_ol_backend_install_host_hooks"] = 1
                required["ps5_ol_table_lookup"] = 1
            }
            $2 == "T" {delete required[$3]}
            $1 == "U" && $2 !~ /^(memcpy|memset|memcmp)$/ {
                print "FAIL: onverwacht ongedefinieerd symbool", $2
                failed = 1
            }
            END {
                for (symbol in required) {
                    print "FAIL: ontbrekende export", symbol
                    failed = 1
                }
                exit failed
            }'
    fi
done
echo "PS5 OBJECTS OK"
