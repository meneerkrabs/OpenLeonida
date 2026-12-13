#!/bin/sh
# Offline, host-only. Scratch onder $TMPDIR. Exitcode != 0 = fout gereproduceerd.
set -u; cd "$(dirname "$0")/.."
T=$(mktemp -d "${TMPDIR:-/tmp}/fdreg.XXXXXX"); trap 'rm -rf "$T"' EXIT; rc=0
for c in 1 2 3; do
  cc -std=gnu17 -g -O0 -fsanitize=address -D_FORTIFY_SOURCE=0 -Wno-unused-function -Wno-sign-compare -Isrc -DCASE=$c \
     tests/flatdeck_startpath_regress.c src/ship_vehicle.c src/ship_bridge.c src/ship_steer.c -lm -o "$T/c$c" || { echo "BUILD FAIL $c"; rc=1; continue; }
  "$T/c$c" 2>&1 | grep -E "CASE|ERROR: AddressSanitizer|READ of size" | head -3 || true
  "$T/c$c" >/dev/null 2>&1 || rc=1
done
exit $rc
