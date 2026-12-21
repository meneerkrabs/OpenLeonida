#!/usr/bin/env python3
"""Import the release's *English keys*. Never extract, let alone execute, the loader."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data/parity"
CONFIG_ROW = re.compile(r"^\| `([^`]+)` \| (.+?): (.+?) \|[ \t]*$", re.MULTILINE)


def version_tag(value):
    if not re.fullmatch(r"v?[0-9]+\.[0-9]+\.[0-9]+", value):
        raise argparse.ArgumentTypeError("expected vX.Y.Z")
    return value if value.startswith("v") else "v" + value


def members(archive, version):
    expected = "LeonidaMenu_" + version
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
        entries = [n for n in names if n.split("/")[-1] == "language.json"]
        if len(entries) != 1:
            raise ValueError("expected one language.json")
        prefix = entries[0][:-len("language.json")]
        if prefix != expected + "/" and not (prefix == "" and archive.stem == expected):
            raise ValueError(f"expected {expected}/language.json or matching flat ZIP")
        result = {}
        for name in ("language.json", "CONFIG.md"):
            path = prefix + name
            if path not in names:
                continue
            if names.count(path) != 1 or z.getinfo(path).file_size > 2 * 1024 * 1024:
                raise ValueError(f"duplicate or oversized {name}")
            result[name] = z.read(path)
        return result


def reference(files, destination):
    language = json.loads(files["language.json"].decode("utf-8-sig"))
    if not isinstance(language, dict) or not all(isinstance(v, str) for v in language.values()):
        raise ValueError("expected a flat English-to-translation object")
    keys = {k for k in language if not k.startswith("_")}
    if not keys or "" in keys:
        raise ValueError("empty language inventory or key")

    rows = {}
    def add(page, key, source, **metadata):
        rows[page, key] = dict(page=page, key=key, source=source, **metadata)

    # Frozen crosswalk, NOT today's implementation. Deleting a C row must never
    # remove it from the reference, even if the same archive is imported later.
    notes = destination / "annotations.json"
    for path, source in [(DATA / "v06-hints.json", "v0.6 hint"), (notes, "reviewed hint")]:
        if path == notes and not path.exists():
            continue
        groups = json.loads(path.read_text(encoding="utf-8"))
        for page, labels in groups.items():
            if not page or not isinstance(labels, list):
                raise ValueError(f"invalid page in {path.name}")
            for label in labels:
                if label in keys:
                    add(page, label, source)
                elif path == notes:
                    raise ValueError(f"annotation not in language.json: {label!r}")

    # CONFIG is the only structured page/row inventory in the release. It is
    # incomplete (saved options only), and some descriptions can be stale.
    excluded = []
    config = files.get("CONFIG.md", b"").decode("utf-8-sig").replace("\r\n", "\n")
    for setting, page, label in CONFIG_ROW.findall(config):
        if label not in keys:
            excluded.append(setting)
            continue
        if page == "Extras" and setting.startswith("extras"):
            page = "Vehicle / Extras"
        if page == "Settings" and setting in ("settingsFreezeSpawnedObjects", "settingsShowSpawnedOnMap"):
            page = "Spooner / Settings"
        add(page, label, "CONFIG.md", config=setting)

    return {"schema": 1, "version": destination.name,
            "sha256": {name: hashlib.sha256(raw).hexdigest() for name, raw in files.items()},
            "key_count": len(keys), "config_without_key": sorted(excluded),
            "rows": [rows[k] for k in sorted(rows)],
            "unplaced": sorted(keys - {key for _, key in rows})}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--version", type=version_tag, required=True)
    parser.add_argument("--data-dir", type=Path, default=DATA)
    args = parser.parse_args()
    dest = args.data_dir / args.version
    try:
        ref = reference(members(args.archive, args.version), dest)
        dest.mkdir(parents=True, exist_ok=True)
        (dest / "rows.json").write_text(json.dumps(ref, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError, zipfile.BadZipFile, RuntimeError) as error:
        parser.error(str(error))
    pages = {row["page"] for row in ref["rows"]}
    print(f"{args.version}: {ref['key_count']} texts; {len(ref['rows'])} page/key pairs on "
          f"{len(pages)} pages; {len(ref['unplaced'])} unplaced; "
          f"{len(ref['config_without_key'])} config labels not in language.json")


if __name__ == "__main__":
    main()
