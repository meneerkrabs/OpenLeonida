"""Read active C menu initializers and exercise their existing host contracts."""
import asyncio
import json
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path


MENU = Path(__file__).resolve().parents[1] / "LeonidaMenu"
SRC = MENU / "src"
sys.path.insert(0, str(MENU.parent / "tools/parity"))
import v06_worklist  # type: ignore[import-not-found]

CASE = r"[A-Za-z_]\w*\.test_\w+"
FIELDS = "type page action flags arg label value min max step reserved_24 names text".split()


@dataclass(frozen=True)
class Item:
    table: str
    label: str
    binding: str
    marker: str
    note: str


async def run_hosts(rows):
    """Compile once per host module, with isolated processes and bounded concurrency."""
    groups = {}
    for row in rows:
        module, case = row["module"], row["case"]
        if module:
            if not re.fullmatch(r"[a-z][a-z0-9_]*", module) or not re.fullmatch(CASE, case):
                raise ValueError(f"bad host target: {module}.{case}")
            groups.setdefault(module, set()).add(f"test_{module}.{case}")

    slots = asyncio.Semaphore(4)
    failures = {}

    async def run(module, cases):
        async with slots:
            proc = await asyncio.create_subprocess_exec(
                sys.executable, "-m", "unittest", "-q", *sorted(cases), cwd=MENU / "tests",
                stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT)
            try:
                output, _ = await asyncio.wait_for(proc.communicate(), timeout=120)
            except asyncio.TimeoutError:
                proc.kill()
                await proc.wait()
                failures[module] = "host tests timed out"
                return
            text = output.decode(errors="replace")
            if proc.returncode or "skipped=" in text or not re.search(rf"Ran {len(cases)} tests? in ", text):
                failures[module] = text or "host process exited without a result"

    await asyncio.gather(*(run(module, cases) for module, cases in groups.items()))
    return failures


def summary(rows, success):
    counts = v06_worklist.counts(rows)
    ports = [r for r in rows if r["status"] == "ported"]
    host_cases = {(r["module"], r["case"]) for r in ports if r["module"] and r["case"]}
    return f"""## v0.6 menu parity: {'PASS' if success else 'FAIL'}

Inventory across {len({r['table'] for r in rows})} C tables (not a PS5 measurement):

| Ported | Blocked | Open | Retired | Total |
| ---: | ---: | ---: | ---: | ---: |
| {counts['ported']} | {counts['blocked']} | {counts['open']} | {counts['retired']} | {len(rows)} |

{v06_worklist.breakdown(counts)}

Ported rows require a defined C handler and a passing host case
({len(host_cases)} distinct cases; shared workers run once).
A failed run invalidates the inventory check. See the test log for details.
"""


def declarations(path):
    # Mach-O rejects the ELF section names. Keep the actual types and macros.
    output = subprocess.check_output([
        "clang", "-std=gnu17", "-D__attribute__(x)=", "-I", str(SRC),
        "-fsyntax-only", "-Xclang", "-ast-dump=json", str(path)], timeout=30)
    return [d for d in json.loads(output)["inner"]
            if "includedFrom" not in d.get("loc", {})]


def field_value(node, source):
    if node["kind"] == "ImplicitValueInitExpr":
        return "0"
    while node["kind"] == "ImplicitCastExpr":
        node, = node["inner"]
    if node["kind"] == "IntegerLiteral":
        return node["value"]
    if node["kind"] == "StringLiteral":
        return json.loads(node["value"])
    start, end = (node["range"][k] for k in ("begin", "end"))
    start = start.get("expansionLoc", start)
    end = end.get("expansionLoc", end)
    text = source[start["offset"]:end["offset"] + end["tokLen"]].decode()
    return "".join(text.split())


def functions(path):
    return {d["name"] for d in declarations(path) if d["kind"] == "FunctionDecl"
            and any(n["kind"] == "CompoundStmt" and n.get("inner") for n in d.get("inner", []))}


def check_row(row, items, definitions):
    matches = [i for i in items if (i.table, i.label) == (row["table"], row["label"])]
    if row["status"] == "retired":
        check_retired(row, items, matches)
        return
    if len(matches) != 1:
        raise AssertionError(f"expected exactly one initializer, found {len(matches)}")
    item, = matches
    for key in ("binding", "marker"):
        actual = getattr(item, key)
        if actual != row[key]:
            raise AssertionError(f"{key}: inventory {row[key]!r}, C source {actual!r}")

    reason = row["reason"].strip()
    module, handler, case = row["module"], row["handler"], row["case"]
    # Old "needs" comments also cover ports awaiting console or tick integration.
    if module or handler or case:
        if reason or item.marker not in {"needs", "partial", "connected", "verified", "ported"}:
            raise AssertionError("inconsistent handler evidence or source marker")
        if not re.fullmatch(CASE, case):
            raise AssertionError("expected a host Class.test_method")
        if handler not in definitions.get(module, set()):
            raise AssertionError(f"no definition of {handler} in {module}.c")
        observed = "ported"  # provisional until the associated host test passes
    else:
        if not reason or reason not in item.note or item.marker not in {"needs", "open"}:
            raise AssertionError("missing blocker or reason not found in the row annotation")
        observed = {"needs": "blocked", "open": "open"}.get(item.marker)
    if observed != row["status"]:
        raise AssertionError(f"status: inventory {row['status']!r}, source evidence {observed!r}")


def check_retired(row, items, matches):
    """A retired row stays as history: it needs a reason, no handler claim and no way back into the menu."""
    if matches:
        raise AssertionError(f"retired row is still an initializer: {row['label']!r}")
    if any(i.table == row["table"] and i.binding == row["binding"] for i in items):
        raise AssertionError(f"retired binding is still offered: {row['binding']!r}")
    if not row["reason"].strip() or row["module"] or row["handler"] or row["case"]:
        raise AssertionError("a retired row needs a reason and no handler evidence")


def read_table(path):
    source = path.read_bytes()  # Clang reports byte offsets, not character offsets.
    text = source.decode()
    lines = text.splitlines()
    items = []
    for decl in declarations(path):
        if not (decl.get("init") and decl["type"]["qualType"].startswith("const MenuItem[")):
            continue
        for row in decl["inner"][0]["inner"]:
            # Clang orders both designated and positional initializers by field.
            if len(row["inner"]) != len(FIELDS):
                raise ValueError(f"{path}: unexpected MenuItem layout")
            values = {k: field_value(v, source) for k, v in zip(FIELDS, row["inner"])}
            if values["type"] == "6":  # a header may repeat a toggle's label
                continue
            label = values.pop("label")
            binding = " ".join(f"{k}={v}" for k, v in values.items() if k == "type" or v != "0")
            first = row["range"]["begin"]["line"]
            last = row["range"]["end"].get("line", first)
            note = lines[last - 1].split("}", 1)[-1]
            if not note.strip(", \t") and first > 1 and lines[first - 2].strip().startswith("/* effect:"):
                note = lines[first - 2]
            if path.name == "menu_consumables.c" and values["action"] == "61" and "effect:" not in note:
                # The shared annotation identifies the remaining Ground and carry gaps.
                note = text.split("*/", 1)[0]
            match = re.search(r"effect:\s*(\w+)", note)
            marker = match[1] if match else ""
            if "deels (fun_vehicle)" in note:
                marker = "partial"
            items.append(Item(decl["name"], label, binding, marker, note.strip()))
    return items
