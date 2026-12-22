#!/usr/bin/env bash
# Caller chooses the output directory; never install files or contact a console.
set -euo pipefail
cd "$(dirname "$0")/.."
vise=../../tools/romp/vise-luau
cmake -S "$vise/luau" -B target/luau -DLUAU_BUILD_TESTS=OFF -DLUAU_BUILD_CLI=ON \
    -DLUAU_EXTERN_C=ON -DCMAKE_BUILD_TYPE=Release
cmake --build target/luau --target Luau.Compile.CLI --parallel 4
target/luau/luau-compile --binary -O0 -g0 menu/shop.luau | python3 -c '
from pathlib import Path
import sys
code = sys.stdin.buffer.read(8193)
if not 1 < len(code) <= 8192 or code[0] != 14:
    raise SystemExit("expected bounded Luau v14 bytecode")
Path(sys.argv[1]).write_text("".join(f"0x{b:02x}," for b in code) + "\n", encoding="ascii")
' "$1/pm_bytecode.h"
