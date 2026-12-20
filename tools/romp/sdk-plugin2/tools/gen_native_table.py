#!/usr/bin/env python3
"""Genereer de gesorteerde OpenLeonida-tabel of vergelijk byte voor byte."""
import argparse
import csv
import hashlib
import io
import os
from pathlib import Path
import re

os.environ["TMPDIR"] = str(Path(__file__).resolve().parents[1] / "build/tmp")


def hex64(value, line):
    if not re.fullmatch(r"(?:0[xX])?[0-9a-fA-F]{1,16}", value):
        raise ValueError(f"regel {line}: ongeldige hex {value!r}")
    return int(value, 16)


def generate(raw):
    rows = csv.DictReader(io.StringIO(raw.decode("utf-8-sig")), delimiter="\t", strict=True)
    names = rows.fieldnames or []
    if any(names.count(key) != 1 for key in ("joaat-hash", "ps5_handler")):
        raise ValueError("joaat-hash en ps5_handler elk precies eenmaal vereist")
    seen = set()
    entries = []
    for row in rows:
        if None in row or None in row.values():
            raise ValueError(f"regel {rows.line_num}: onjuist aantal velden")
        key = hex64(row["joaat-hash"], rows.line_num)
        if key in seen:
            raise ValueError(f"regel {rows.line_num}: dubbele hash {key:#x}")
        seen.add(key)
        address = hex64(row["ps5_handler"] or "0", rows.line_num)
        if address:
            entries.append((key, address))
    count = len(entries)
    lines = [f"/* TSV sha256: {hashlib.sha256(raw).hexdigest()}",
             f" * rows: {len(seen)} entries: {count} skipped: {len(seen)-count} */",
             '#include "ps5_vise_backend_openleonida.h"', ""]
    if entries:
        lines.append("static const ps5_ol_native_entry_t entries[] = {")
        lines.extend(f"    {{ 0x{key:016X}ull, 0x{addr:x}ull }}," for key, addr in sorted(entries))
        lines.append("};")
    lines.append("const ps5_ol_table_t ol_native_table = { " +
                 ("entries, sizeof entries / sizeof entries[0]" if entries else "NULL, 0") + " };")
    return ("\n".join(lines) + "\n").encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tsv", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        result = generate(args.tsv.read_bytes())
        if args.check:
            if args.out.read_bytes() != result:
                parser.error(f"{args.out} wijkt af van de TSV")
        else:
            args.out.write_bytes(result)
    except (ValueError, OSError, csv.Error) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
