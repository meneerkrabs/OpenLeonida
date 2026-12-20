#!/opt/homebrew/bin/bash
cd "$(dirname "$0")" || exit 99
LL=/opt/homebrew/opt/llvm@22/bin
echo "== run meta =="; echo "rc=$(cat rc.txt 2>/dev/null)"; [ -f start.epoch ] && [ -f end.epoch ] && echo "duur_s=$(( $(cat end.epoch) - $(cat start.epoch) ))"
echo "== ref/probe intact? (empty = yes) =="; shasum -c ref.sha 2>&1 | grep -v ': OK$' | head -5; find ref probe -newer prompt.md -type f 2>/dev/null | grep -v 'p\.o$' | head -5
echo "== files =="; for f in src/deck_plugin.c include/deck_plugin.h src/deck_floor_window.inc tests/floor_window_expect.inc tools/extract_floor_window.py tools/window_ascii.txt tests/host_test.c build_host.sh build_ps5.sh README.md; do if [ -f "$f" ]; then printf '%6d lines  %s\n' "$(wc -l < "$f")" "$f"; else echo "MISSING $f"; fi; done
echo "== forbidden in plugin src =="; grep -n -E '#[[:space:]]*include[[:space:]]*<(math|stdio|stdlib|string|windows)' src/deck_plugin.c || echo "no forbidden includes"; grep -n -i -E 'windows\.h|d3d|dxgi|__declspec|malloc|printf|long double|__int128' src/deck_plugin.c || echo "no windows/d3d/malloc/printf/long double refs"
[ -d build ] && mv build "build.codex.$(date +%s)"
mkdir -p verify
echo "== build_host.sh (fresh) =="; ./build_host.sh > verify/host.log 2>&1; echo "build_host rc=$?"
echo "cases: PASS=$(grep -c '\[PASS\]' verify/host.log) FAIL=$(grep -c '\[FAIL\]' verify/host.log)"; echo "summary: $(grep -E 'HOST TESTS' verify/host.log | tr '\n' '|')"; echo "sanitizer lines: $(grep -E -i 'SANITIZER|sanitiz' verify/host.log | head -3 | tr '\n' '|')"
echo "case names: $(grep '\[PASS\]' verify/host.log | sed 's/\[PASS\] //' | awk '!s[$0]++' | tr '\n' ';' | cut -c1-1500)"; echo "-- log tail:"; tail -8 verify/host.log | cut -c1-200
echo "== build_ps5.sh (fresh) =="; ./build_ps5.sh > verify/ps5.log 2>&1; echo "build_ps5 rc=$?"; tail -14 verify/ps5.log | cut -c1-200
echo "== PS5 object independent =="; ls -l build/ps5/deck_plugin.o; file build/ps5/deck_plugin.o; echo "-- nm:"; nm build/ps5/deck_plugin.o | head -70; echo "-- defined T count: $($LL/llvm-nm -g --defined-only build/ps5/deck_plugin.o | grep -c ' T ')  vise_plugin_* : $($LL/llvm-nm -g --defined-only build/ps5/deck_plugin.o | grep ' T vise_plugin_' | tr '\n' ' ')"; echo "-- undefined: $(nm -u build/ps5/deck_plugin.o | tr '\n' ' ')"
echo "-- sections:"; $LL/llvm-size build/ps5/deck_plugin.o 2>&1 | head -4; echo "-- DEFAULT-visibility defined globals (expect only vise_plugin_*):"; $LL/llvm-readelf -s build/ps5/deck_plugin.o 2>&1 | awk '$5=="GLOBAL" && $7!="UND" && $6=="DEFAULT" {print "   ", $4, $6, $8}'
[ -f verify_expect.py ] && { echo "== independent window cross-check =="; python3 verify_expect.py 2>&1 | tail -15; }
echo "== window ascii =="; cat tools/window_ascii.txt 2>/dev/null | cut -c1-100 | head -70
echo "== mutation check =="; python3 mutate.py --deadline 300 --jobs 6 --json verify/mut.json > verify/mutate.log 2>&1; cat verify/mutate.log
