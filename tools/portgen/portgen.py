#!/usr/bin/env python3
"""Plan a release port from a ZIP or existing parity reference. Never run the archive."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import sys
import sqlite3
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/parity"))
import check_parity as parity  # type: ignore[import-not-found]
import import_reference as importer  # type: ignore[import-not-found]
import v06_worklist  # type: ignore[import-not-found]
import actions
import c_menu
import definition
import recipes
import plan
import rust

LEGACY = ROOT / "tests/portgen/fixtures/v0.6/rows.json"


def number(tag):
    if tag != "v0.6" and tag != importer.version_tag(tag):
        raise ValueError("expected a version directory")
    return tuple(map(int, tag[1:].split(".")))


def previous_path(data, version, previous):
    if previous:
        if previous == "v0.6":
            return LEGACY, previous
        path = Path(previous)
        if path.is_file():
            return path, None
        tag = importer.version_tag(previous)
        return data / tag / "rows.json", tag
    choices = {"v0.6": LEGACY}
    for path in data.glob("v*/rows.json"):
        choices[path.parent.name] = path
    older = [v for v in choices if number(v) < number(version)]
    if not older:
        raise ValueError("no older reference; supply --previous")
    tag = max(older, key=number)
    return choices[tag], tag


def unique(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ValueError("duplicate JSON key")
    return obj


def validate(ref, tag):
    if (ref["schema"] != 1 or ref["version"] != tag or not isinstance(ref["rows"], list)
            or not ref["rows"] or not isinstance(ref["unplaced"], list)):
        raise ValueError("wrong schema/version or empty rows")
    placed = {k for p, k in plan.index(ref)}
    loose = set(ref["unplaced"])
    if (placed & loose or len(loose) != len(ref["unplaced"])
            or len(placed | loose) != ref["key_count"]):
        raise ValueError("inconsistent language inventory")
    values = list(loose)
    for row in ref["rows"]:
        values.extend((row["page"], row["key"], row["source"]))
        values.extend(row[k] for k in ("label", "config") if k in row)
    if any(not isinstance(s, str) or not s or "\0" in s for s in values):
        raise ValueError("expected non-empty text without NUL")


def guard(path, ref, evidence):
    """Never lower a reviewed floor, even when total coverage rises."""
    base = path.with_name("baseline.json")
    if not base.exists():
        return
    pin = json.loads(base.read_bytes(), object_pairs_hook=unique)
    if (pin["schema"] != 1 or pin["version"] != ref["version"]
            or pin["rows_sha256"] != hashlib.sha256(path.read_bytes()).hexdigest()):
        raise ValueError(f"baseline drift for {ref['version']}")
    required = parity.pairs(pin["implemented"])
    lost = {pair for pair in required if evidence.get(pair, {}).get("status") != "implemented"}
    if lost or not required <= plan.index(ref).keys():
        raise ValueError(f"{ref['version']}: lost or invalid pinned pairs; run check_parity.py")


def reference(args, dest, evidence):
    path, tag = previous_path(args.data_dir, args.version, args.previous)
    old = json.loads(path.read_bytes(), object_pairs_hook=unique)
    validate(old, tag or old["version"])
    if number(old["version"]) >= number(args.version):
        raise ValueError("previous version must be older")
    guard(path, old, evidence)
    src = args.data_dir / args.version
    source = src / "rows.json"
    target = dest / "rows.json"
    if args.archive:
        files = importer.members(args.archive, args.version)
        json.loads(files["language.json"].decode("utf-8-sig"), object_pairs_hook=unique)
        new = importer.reference(files, src)
        parity.save(target, new)
    else:
        raw = source.read_bytes()
        new = json.loads(raw, object_pairs_hook=unique)
        target.write_bytes(raw)
    validate(new, args.version)
    if (src / "baseline.json").exists() and source.read_bytes() != target.read_bytes():
        raise ValueError("reference drift: use a new version or review outside portgen")
    guard(source, new, evidence)
    return old, new


def generate(args, dest):
    recipes.verify_natives(args.db, args.native_index)
    evidence = parity.inventory(ROOT)
    old, new = reference(args, dest, evidence)
    diff = plan.delta(old, new)
    wired = any(evidence.get(pair, {}).get("status") == "implemented" for pair in plan.index(new))
    if args.apply and not wired:
        raise ValueError("refusing empty baseline")
    report = parity.compare(dest, evidence, set(), 0, wired)
    spec = plan.todo(diff, new, evidence)
    actions.bind(ROOT, spec)
    c_menu.emit(dest, spec)
    parity.save(dest / "todo.json", spec)
    (dest / "todo.md").write_text(plan.checklist(spec), encoding="utf-8")
    if args.scaffold:
        tests = dest / "scaffolds/test_delta.py"
        tests.parent.mkdir(exist_ok=True)
        tests.write_text(plan.scaffold(spec["items"]), encoding="utf-8")
    if args.emit == "rust":
        rust.emit(dest / "rust", spec)
    parity.save(dest / "delta.json", diff)
    summary, details = plan.reports(diff, report["totals"]["implemented"], spec)
    with (ROOT / "tests/data/v06_rows.csv").open(encoding="utf-8", newline="") as stream:
        stats = v06_worklist.counts(csv.DictReader(stream))
    parity.save(dest / "v06_worklist.json", stats)
    summary += (f"\nv0.6 worklist (separate host gate): {stats['ported']} ported, "
                f"{stats['blocked']} blocked, {stats['open']} open, {stats['retired']} retired.\n\n{v06_worklist.breakdown(stats)}\n")
    summary += definition.emit(dest / "definition", new, evidence, args.luau_compile)
    (dest / "summary.md").write_text(summary, encoding="utf-8")
    (dest / "delta.md").write_text(details, encoding="utf-8")
    return summary


def publish(args):
    out = args.out / args.version
    data = args.data_dir / args.version
    if out.resolve() == data.resolve():
        raise ValueError("keep output separate from data")
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out) as temp:
        dest = Path(temp) / args.version
        dest.mkdir()
        summary = generate(args, dest)
        out.mkdir(exist_ok=True)
        # Source-only runs must not leave older bytecode/scripts active.
        scripts = out / "definition/scripts"
        if scripts.is_symlink() or (out / "definition").is_symlink():
            raise ValueError("refusing symlinked definition output")
        for path in scripts.glob("*.luau*"):
            if path.suffix in (".luau", ".luauc") and not (dest / path.relative_to(out)).exists():
                path.unlink()
        for optional in ("baseline.json", "scaffolds/test_delta.py", "rust/menu_rows.rs", "rust/test_rows.py"):
            if not (dest / optional).exists():
                (out / optional).unlink(missing_ok=True)
        for p in dest.rglob("*"):
            if p.is_file():
                target = out / p.relative_to(dest)
                target.parent.mkdir(exist_ok=True)
                p.replace(target)
        if args.apply:
            data.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=data) as stage:
                for name in ("rows.json", "baseline.json"):
                    (Path(stage) / name).write_bytes((out / name).read_bytes())
                for name in ("rows.json", "baseline.json"):
                    (Path(stage) / name).replace(data / name)
    print(summary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", nargs="?", type=Path, help="otherwise use data/parity/<version>")
    parser.add_argument("--version", type=importer.version_tag, required=True)
    parser.add_argument("--previous", help="older version or rows.json path (default: nearest older)")
    parser.add_argument("--data-dir", type=Path, default=importer.DATA)
    parser.add_argument("--out", type=Path, default=ROOT / "build/portgen")
    parser.add_argument("--scaffold", action="store_true", help="generate red row tests outside discovery")
    parser.add_argument("--apply", action="store_true", help="install reviewed rows and baseline")
    parser.add_argument("--emit", choices=["rust"], help="emit a no_std row table and host test")
    parser.add_argument("--db", type=Path, help="check reviewed hashes and signatures against read-only SQLite")
    parser.add_argument("--native-index", type=Path, help="verify the pinned gta6.gg index as in Native DB CI")
    parser.add_argument("--luau-compile", type=Path, help="also emit bytecode with the trusted VISE host compiler")
    args = parser.parse_args()
    try:
        publish(args)
    except (OSError, ValueError, TypeError, KeyError, RuntimeError, sqlite3.Error, zipfile.BadZipFile,
            argparse.ArgumentTypeError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()