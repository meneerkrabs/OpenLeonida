"""Vergelijk de canonieke invoer met alle meegeleverde kopieën."""
import hashlib
import os
from pathlib import Path

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
adapter = Path("../../inputs/sdk-integratie")
deck = Path("../../inputs/sdk-deck-plugin-v2")
runtime = deck / "ref/ps5-runtime"
lines = []


def check(dest, *sources):
    data = Path(dest).read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    for src in sources:
        other = src.read_bytes()
        if hashlib.sha256(other).hexdigest() != digest or other != data:
            raise SystemExit(f"verschil tussen {src} en {dest}")
    lines.append(f"{digest}  {dest} = " + " = ".join(map(str, sources)))


for item in ("include/ps5_vise_host.h", "src/ps5_vise_host.c"):
    check(item, adapter / item, runtime / item)
for item in ("src/ps5_vise_backend_openleonida.c", "include/ps5_vise_backend_openleonida.h"):
    check(item, adapter / item)
for item in ("src/deck_plugin.c", "src/deck_floor_window.inc", "include/deck_plugin.h",
             "tests/dek14_walkmap_expect.inc"):
    check(item, deck / item)
for item in sorted((adapter / "vendor/VISE/sdk/include").glob("*")):
    check(item.relative_to(adapter), item, deck / "ref/VISE-sdk/include" / item.name)
check("tests/runtime_test.c", runtime / "tests/host_test.c", adapter / "tests/runtime_test.c")
check("tests/adapter_test.c", adapter / "tests/adapter_test.c")
# All v2 test lines must remain, in order, alongside the extra corridor tests.
local = Path("tests/deck_test.c").read_bytes()
remaining = iter(local.splitlines(keepends=True))
for line in (deck / "tests/host_test.c").read_bytes().splitlines(keepends=True):
    if line not in remaining:
        raise SystemExit(f"ontbrekende v2-testregel: {line!r}")
check("data/native_table.tsv", adapter / "data/native_table.tsv")
Path("build/herkomst.sha256").write_text("\n".join(lines) + "\n")
print(f"{len(lines)} bestanden bytegelijk, zie build/herkomst.sha256")
