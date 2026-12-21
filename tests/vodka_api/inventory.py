"""Optional v7 source audit. Read Rust as text; don't build or execute the mod."""
from pathlib import Path
import re
import runpy
import sys

ROOT = Path(__file__).resolve().parents[2]
SDK = ROOT / "compat/vodka"
EXPECTED = {
    "scriptRegister": "register(module, script)",
    "scriptWait": "(api.wait)(0)",
    "nativeInit": "(api.init)(0x6471_f11f_f69d_8a77)",
    "nativeCall": "(api.call)()",
}


def bindings(root):
    sdk = (SDK / "vicehook.h").read_text()
    names = set(re.findall(r"^\w+[ *]+(\w+)\(", sdk, re.M)) - {"ViceHookOnLoad"}
    assert len(names) == 306, len(names)
    source = root / "apps/phonemod/src/vicehook.rs"
    # The v7 Windows bindings use s!("..."); VISE uses c"..." instead.
    lookup = re.compile(r'\bGetProcAddress\s*\([^,]+,\s*(?:s!\(\s*|c)"(\w+)"')
    found = {}
    for path in root.rglob("*.rs"):
        text = path.read_text(encoding="utf-8")
        for match in lookup.finditer(text):
            name = match[1]
            if name in names:
                assert path == source and name not in found, (path, name)
                found[name] = text.count("\n", 0, match.start()) + 1
    assert found.keys() == EXPECTED.keys(), found
    text = source.read_text(encoding="utf-8")
    assert set(lookup.findall(text)) == set(found) | {"vise_compat_vicehook_init"}
    for name, expression in EXPECTED.items():
        assert text.count(expression) == 1, name
        line = text.count("\n", 0, text.index(expression)) + 1
        print(f"P0 {name}: vicehook.rs:{found[name]} -> {line} {expression}")


def native_coverage(root):
    table = (root / "crates/modsig/src/table.rs").read_text()
    groups = (root / "apps/larp/src/modaddr.rs").read_text()
    block = re.search(r"const CORE: .*? = \[(.*?)\];", groups, re.S)
    assert block, "missing CORE declaration"
    core = set(re.findall(r'"(\w+)"', block[1]))
    rows = re.findall(r'^\s*native\("[^"]+",\s*0x[\da-fA-F_]+,\s*"(\w+)",\s*(0x[\da-fA-F_]+)\)',
                      table, re.M)
    ids = {int(number, 16) for _, number in rows}
    required = {int(number, 16) for group, number in rows if group in core}
    mapped = set(runpy.run_path(str(SDK / "native_ids.py"))["mapped_ids"]())
    assert len(ids) == len(rows) == len(re.findall(r"^\s*native\(", table, re.M)) == 439
    assert len(core) == 11 and len(required) == 66
    assert len(ids & mapped) == 433 and required - mapped == {0x9CE61954D5D63565}
    print(f"Mapped, not callable: {len(ids & mapped)}/{len(ids)} modsig IDs, "
          f"{len(required & mapped)}/{len(required)} CORE; {len(mapped)} mapped in repository")


if __name__ == "__main__":
    root = Path(sys.argv[1])
    bindings(root)
    native_coverage(root)
