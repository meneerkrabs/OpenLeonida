#!/bin/sh
# flatdeck_chain250: offline, host-only. Geen console, geen deploy. Scratch alleen onder $TMPDIR.
set -u
cd "$(dirname "$0")/.."
T=$(mktemp -d "${TMPDIR:-/tmp}/flatdeck250.XXXXXX"); trap 'rm -rf "$T"' EXIT
SRC="src/mcp_menu.c src/vehx_menu.c src/tables/menu_vehx.c src/ship_vehicle.c src/ship_bridge.c src/ship_steer.c"
rc=0
# statische koppeling: de echte tick roept ship_deck_tick, en die roept flatdeck_tick
grep -q 'ship_deck_tick();' src/teleport.c && echo "PASS K1 teleport_tick roept ship_deck_tick" || { echo "FAIL K1 ship_deck_tick niet aangeroepen in teleport.c"; rc=1; }
grep -q '^    flatdeck_tick();' src/ship_deck.c && echo "PASS K2 ship_deck_tick roept flatdeck_tick" || { echo "FAIL K2"; rc=1; }
for mode in prod proven; do
  D=""; [ $mode = proven ] && D="-DCHAIN_PROVEN=1"
  echo "== $mode =="
  cc -std=gnu17 -Wall -D_FORTIFY_SOURCE=0 -Wno-unused-function -Isrc $D tests/flatdeck_chain250.c $SRC -lm -o "$T/$mode" || { echo "BUILD FAIL $mode"; rc=1; continue; }
  "$T/$mode" || rc=1
done
exit $rc
