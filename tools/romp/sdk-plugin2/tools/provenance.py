"""Vergelijk de canonieke invoer met alle meegeleverde kopieën."""
import hashlib
import os
from pathlib import Path

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
inputs = Path("../../in")
base = inputs / "sdk-integratie"
deck = inputs / "sdk-deck-plugin-v2"
runtime = inputs / "ps5-runtime"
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
    check(item, runtime / item, base / item, deck / "ref/ps5-runtime" / item)
check("tests/runtime_test.c", runtime / "tests/host_test.c", base / "tests/runtime_test.c")
for item in ("src/ps5_vise_backend_openleonida.c", "include/ps5_vise_backend_openleonida.h",
             "include/ol_action_native.h", "src/ol_freestanding_libc.c", "tests/adapter_test.c",
             "tests/integration_test.c", "tests/generator_test.py", "data/native_table.tsv",
             "patches/01-vise.patch", "src/ol_native_table_data.c", "tools/gen_native_table.py",
             "tools/prepare_menu.py", "tools/compare_sdk.py", "build_host.sh", "build_ps5.sh"):
    check(item, base / item)
for item in ("src/deck_plugin.c", "include/deck_plugin.h"):
    check(item, deck / item, base / item)
for item in ("src/deck_floor_window.inc", "tests/dek14_walkmap_expect.inc"):
    check(item, deck / item)
check("tests/deck_test.c", deck / "tests/host_test.c")
for item in ("data/dek14-twee-zijgangen-195.json", "tools/gen_dek14_walkmap.py",
             "tools/test_gen_dek14_walkmap.py"):
    check(Path("deck-map") / item, deck / item)
check("src/halfhp_plugin.cpp", inputs / "vise-halfhp-ps5/src/plugin.cpp")
for header in sorted((base / "vendor/VISE/sdk/include").glob("*")):
    check(header.relative_to(base), header, deck / "ref/VISE-sdk/include" / header.name)
Path("build/herkomst.sha256").write_text("\n".join(lines) + "\n")
print(f"{len(lines)} bestanden bytegelijk, zie build/herkomst.sha256")
