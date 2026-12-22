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
    phone = (root / "apps/larp/src/visephone.rs").read_text(encoding="utf-8")
    assert set(lookup.findall(phone)) == {"vise_core_get_status", "vise_core_get_gameui_api"}
    offsets = {name: int(n) for name, n in re.findall(
        r"offset_of!\(GameUi, (\w+)\), (\d+)", phone)}
    # Join the v7 consumer's own layout assertions to the compiled C probe.
    fields = {"add": "phone_app_add", "remove": "phone_app_remove",
              "is_open": "phone_is_open", "poll": "phone_app_poll",
              "mission_flag_get_through_messages": "unused4",
              "after_rgba_through_text_clear": "unused5"}
    fake = (ROOT / "tests/vodka_api/fake_shop.c").read_text(encoding="utf-8")
    slots = {name: int(n) for name, n in re.findall(r"SLOT\((\w+), (\d+)\);", fake)}
    assert len(slots) == 12 and slots == {fields.get(k, k): v for k, v in offsets.items()}
    assert "size_of::<GameUi>(), 648" in phone and "size_of::<CoreStatus>(), 40" in phone
    lifecycle = (root / "apps/larp/src/visephone_lifecycle.rs").read_text(encoding="utf-8")
    state_offsets = re.findall(r"offset_of!\(State, (\w+)\), (\d+)", lifecycle)
    assert len(set(state_offsets)) == 3 and "size_of::<State>(), 128" in lifecycle
    for name, offset in state_offsets:
        assert f"offsetof(vise_gameui_phone_state_v1, {name}) == {offset}" in fake, name
    print("Optional VISE: both getters; v7 context, 9 slot offsets, 392/600/648 byte prefixes and 128-byte state")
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
