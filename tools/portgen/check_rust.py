"""Compile the emitted no_std crate, then compare actual host output with the reference."""
import json
from pathlib import Path
import os
import struct
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PROBE = """
use std::io::Write;
use menu_rows::{row_at, ROWS};
extern "C" { fn portgen_test_callback(i: usize, selected: i32, direction: i32) -> i32; }
extern "C" fn bridge(i: usize, selected: i32, direction: i32) -> i32 {
    // Host-only spy, linked from test_dispatch.c and bounded by portgen_count.
    unsafe { portgen_test_callback(i, selected, direction) }
}
fn main() {
    let mut out = std::io::stdout().lock();
    for (i, &(page, label, key, _, _)) in ROWS.iter().enumerate() {
        let row = row_at(i);
        assert_eq!((row.page, row.label, row.key), (page.as_ptr(), label.as_ptr(), key.as_ptr()));
        let a = row.action;
        let rc = row.run.unwrap()(bridge, 3, 1);
        for n in [a.source, a.kind, a.target, a.id, a.arg, rc] {
            out.write_all(&n.to_le_bytes()).unwrap();
        }
        for field in [page, label, key] { out.write_all(field.to_bytes_with_nul()).unwrap(); }
    }
    let end = row_at(ROWS.len());
    assert!(end.run.is_none() && end.page.is_null() && end.label.is_null() && end.key.is_null());
}
"""


def main():
    ref = json.loads((HERE.parent / "rows.json").read_bytes())
    changes = json.loads((HERE.parent / "delta.json").read_bytes())["rows"]
    wanted = {(r["page"], r["key"]) for r in changes["added"] + [c["after"] for c in changes["changed"]]}
    rows = {(r["page"], r["key"]): r.get("label", r["key"]) for r in ref["rows"]}
    if not wanted <= rows.keys():
        raise SystemExit("delta pair missing from reference")
    spec = json.loads((HERE.parent / "todo.json").read_bytes())
    actions = {(t["page"], t["key"]): t["action"] for t in spec["items"]}
    expected = bytearray()
    count = bound = 0
    for i, (p, k) in enumerate(sorted(wanted)):
        a = actions[p, k]
        auto = a["mode"] == "auto"
        count += auto
        bound += a["mode"] == "parameterized"
        values = [a[f] if a[f] is not None else -1 for f in ("source", "type", "target", "action", "arg")]
        expected.extend(struct.pack("<6i", *values, i if auto or a["mode"] == "parameterized" else -1))
        for field in (p, rows[p, k], k):
            expected.extend(field.encode("utf-8") + b"\0")
    with tempfile.TemporaryDirectory() as work:
        rustc = ["rustc", "--edition=2021", "-Dwarnings"]
        lib = Path(work) / "libmenu_rows.rlib"
        probe = Path(work) / "probe"
        obj = Path(work) / "dispatch.o"
        subprocess.run([os.getenv("CC", "cc"), "-std=c11", "-I", "LeonidaMenu/src", "-DPORTGEN_LINKED", "-c",
                        HERE.parent / "test_dispatch.c", "-o", obj], check=True)
        subprocess.run([*rustc, "--crate-type=rlib", HERE / "menu_rows.rs", "-o", lib], check=True)
        subprocess.run([*rustc, "--extern", f"menu_rows={lib}", "-C", f"link-arg={obj}", "-", "-o", probe],
                       input=PROBE.encode(), check=True)
        if subprocess.check_output([probe]) != expected:
            raise SystemExit("compiled row table differs from reference")
    print(f"no_std host check passed: {len(wanted)} rows, {count} dispatches + {bound} with bindings")


if __name__ == "__main__":
    main()