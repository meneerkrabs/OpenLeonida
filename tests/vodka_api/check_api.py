"""Check the frozen SDK surface and mapping without downloading upstream in CI."""
from collections import Counter
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
SDK = ROOT / "compat/vodka"
header = " ".join((SDK / "vicehook.h").read_text().split())
shim = "\n".join(path.read_text() for path in SDK.glob("*.c"))
fake = "\n".join(path.read_text() for path in (ROOT / "tests/vodka_api").glob("fake_*.c"))
doc = (ROOT / "docs/VODKA-API.md").read_text()
rows = [line.split(" | ") for line in doc.splitlines() if line.startswith("| M→H | ")]
seen = set()
adapters = Counter()
counts = dict(AC=0, VISE=0, PE=0, Loopback=0, Design=0, Missing=0)
for _, decl, first, flags, purpose, mapping, ref in rows:
    sig = decl.strip("`")
    name = sig.split("(", 1)[0].split()[-1]
    assert name not in seen and purpose and first, name
    seen.add(name)
    assert sig.replace("()", "(void)") + ";" in header, name
    assert "#L" in ref and "sdk/inc/main.h" in ref, name
    status = mapping.split()[0]
    assert status in {"Loopback", "Design", "Missing"}, (name, status)
    adapters[mapping.split()[1], status] += 1
    implemented = bool(re.search(r"^\w+[ *]+" + name + r"\(", shim, re.M))
    assert implemented == (status == "Loopback"), (name, mapping)
    if implemented:
        assert re.search(r"\b" + name + r"\(", fake), f"not exercised by fake mod: {name}"
    for flag in counts:
        counts[flag] += flag in flags.split() or flag in mapping.split()
assert len(seen) == 306, len(seen)
assert counts == dict(AC=28, VISE=196, PE=265, Loopback=306, Design=0, Missing=0), counts

# The integration ledger must partition the matrix, including unchanged gaps.
ledger = doc.split("### SDK gap ledger", 1)[1].split("### ", 1)[0]
# Freeze the prior partition: totals alone can hide a shift between adapters.
prior_counts = {
    "Tick": "10/0/0", "Native": "5/0/0", "Input": "18/0/0", "Menu": "10/0/0",
    "UI": "47/0/0", "Phone": "14/0/1", "Loader": "6/0/8", "Log": "1/2/0",
    "Build": "0/0/11", "Gameplay": "0/0/73", "Story": "0/0/8", "Save": "0/0/6",
    "Graphics": "0/0/51", "Assets": "0/0/15", "Audio": "0/0/13", "Desktop": "0/0/7",
}
tracked = set()
old = [0, 0, 0]
for line in ledger.splitlines():
    if not line.startswith("| `"):
        continue
    key, before, after, use, owner, limits = line.strip("| ").split(" | ")
    key = key.strip("`")
    assert key not in tracked and use and owner and limits, key
    assert before == prior_counts[key], (key, before)
    tracked.add(key)
    prior = list(map(int, before.split("/")))
    current = [adapters[key, state] for state in ("Loopback", "Design", "Missing")]
    assert after == "/".join(map(str, current)), (key, after, current)
    assert len(prior) == 3 and sum(prior) == sum(current), key
    old = [a + b for a, b in zip(old, prior)]
assert old == [111, 2, 193] and tracked == {name for name, _ in adapters}, tracked
before = "/".join(map(str, old))
after = "/".join(str(counts[k]) for k in ("Loopback", "Design", "Missing"))
assert f"**{before} → {after}**" in ledger

# PandaMart's optional Game UI surface is not part of the 306. Keep the
# documented offsets synchronized with the compiled consumer assertions.
phone = doc.split("### Optional VISE Game UI used by PandaMart", 1)[1].split("## Vicewave", 1)[0]
slots = re.findall(r"^\| (\d+) \w+ \| `status (\w+)\(", phone, re.M)
assert len(slots) == len(set(slots)) == 9
for offset, field in slots:
    assert f"SLOT({field}, {offset});" in fake
    assert f".{field} = " in shim and f".{field}(" in fake, field
for getter in ("vise_core_get_status", "vise_core_get_gameui_api"):
    assert f"int {getter}(" in phone and f"int {getter}(" in shim and f"{getter}(" in fake
print(f"OK: {len(seen)} ViceHook declarations; {counts}")
print(f"OK: {before} -> {after}; separate VISE getters: 2, slots: {len(slots)}")
