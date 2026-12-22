#!/bin/bash
# After building VISE's host compiler and running portgen with --luau-compile.
set -euo pipefail
folder=${1:?expected a generated definition directory}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
v=tools/romp/vise-luau
sdk=tools/romp/sdk-integratie
flags=(-std=c11 -O2 -Wall -Wextra -Werror -I"$v/bindings/src" -I"$sdk/include"
       -I"$sdk/vendor/VISE/sdk/include" -isystem "$v/luau/VM/include")
clang "${flags[@]}" -c "$v/bindings/src/vise_lua_bindings.c" -o "$work/bindings.o"
clang "${flags[@]}" -Wno-missing-field-initializers -c tests/portgen/luau_host.c -o "$work/test.o"
clang++ "$work"/{bindings,test}.o "$v"/build/compiler/libLuau.{VM,Common}.a -o "$work/host"
python3 - "$folder" "$work/host" "$v/build/compiler/luau-compile" <<'PY'
import json
from pathlib import Path
import subprocess
import sys

folder = Path(sys.argv[1])
rows = json.loads((folder / "definition.json").read_bytes())["rows"]
scripts = [folder / (r["action"]["source"] + "c") for r in rows if r["kind"] == "run_lua_script"]
if scripts:
    subprocess.run([sys.argv[2], *scripts], check=True)
print(f"Exercised {len(scripts)} Luau descriptors ({len(set(scripts))} distinct scripts)")

# A compiled MDSL owner now supersedes some recipes. Keep testing their VISE
# traces without publishing a second route or adding scripts to the release.
from tools.portgen import recipes
extra = set(recipes.RULES.values()) - {p.stem for p in scripts}
if extra:
    work = Path(sys.argv[2]).parent
    (work / "scripts").mkdir()
    for name in sorted(extra):
        (work / "scripts" / (name + ".luau")).write_text(recipes.script(name)[0], encoding="ascii")
    recipes.compile_scripts(work, sys.argv[3])
    subprocess.run([sys.argv[2], *sorted((work / "scripts").glob("*.luauc"))], check=True)
    print(f"Exercised {len(extra)} additional recipes outside the release")
PY
