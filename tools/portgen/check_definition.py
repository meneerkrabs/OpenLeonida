#!/usr/bin/env python3
"""Rebuild the complete sidecar and compare every case and artifact to its reference."""
import argparse
import json
from pathlib import Path
import tempfile

import portgen
import definition


def files(root):
    return {p.relative_to(root) for p in root.rglob("*") if p.is_file()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="generated definition/ directory")
    parser.add_argument("--reference", required=True, type=Path, help="independent parity rows.json")
    parser.add_argument("--luau-compile", type=Path, help="require identical bytecode too")
    args = parser.parse_args()
    try:
        ref = json.loads(args.reference.read_bytes(), object_pairs_hook=portgen.unique)
        portgen.validate(ref, ref["version"])
        with tempfile.TemporaryDirectory() as work:
            expected = Path(work) / "definition"
            definition.emit(expected, ref, portgen.parity.inventory(portgen.ROOT), args.luau_compile)
            paths = files(expected)
            if files(args.folder) != paths:
                raise ValueError(f"missing or unexpected artifacts: {sorted(paths ^ files(args.folder))}")
            for name in sorted(paths):
                if (expected / name).read_bytes() != (args.folder / name).read_bytes():
                    raise ValueError(f"stale or edited artifact: {name}")
        report = definition.verify(args.folder, ref, definition.mdsl.classify(ref)["pages"])
        print(f"Portgen: {report['rows']}/{len(ref['rows'])} reference pairs with tested output")
        print(definition.summary(report))
    except (OSError, KeyError, TypeError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
