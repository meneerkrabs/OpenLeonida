"""Check the frozen SDK surface and mapping without downloading upstream in CI."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
SDK = ROOT / "compat/vodka"
header = " ".join((SDK / "vicehook.h").read_text().split())
shim = (SDK / "host.c").read_text()
doc = (ROOT / "docs/VODKA-API.md").read_text()
rows = [line.split(" | ") for line in doc.splitlines() if line.startswith("| M→H | ")]
seen = set()
counts = dict(AC=0, VISE=0, PE=0, Loopback=0)
for _, decl, first, flags, purpose, mapping, ref in rows:
    sig = decl.strip("`")
    name = sig.split("(", 1)[0].split()[-1]
    assert name not in seen and purpose and first, name
    seen.add(name)
    assert sig.replace("()", "(void)") + ";" in header, name
    assert "#L" in ref and "sdk/inc/main.h" in ref, name
    assert bool(re.search(r"^\w+[ *]+" + name + r"\(", shim, re.M)) == (
        "Loopback" in mapping
    ), name
    for flag in counts:
        counts[flag] += flag in flags.split() or flag in mapping.split()
assert len(seen) == 306, len(seen)
assert counts == dict(AC=28, VISE=196, PE=265, Loopback=10), counts
print(f"OK: {len(seen)} ViceHook declarations; {counts}")
