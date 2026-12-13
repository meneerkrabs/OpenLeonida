#!/usr/bin/env python3
"""Patch elfldr zodat hij op 0.0.0.0 luistert in plaats van 127.0.0.1.

De upstream elfldr (ps5-payload-dev) bindt zijn luister-socket op 127.0.0.1, zodat
alleen payloads vanaf de console zelf gestuurd kunnen worden (de watcher doet dat).
Vanaf een andere machine is poort 9021 dan dicht.

De bind staat als losse string in de ELF. Beide strings zijn even lang, dus de patch
verschuift niets en raakt geen enkele offset in de code.

Gebruik:
    python3 tools/patch_elfldr_bind.py --elf elfldr-ps5.elf --out elfldr-net.elf

Exitcodes: 0 = gepatcht en gecontroleerd, 1 = string niet gevonden of al gepatcht, 2 = fout.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import sys

LOOPBACK = b"127.0.0.1\x00"
ANY = b"0.0.0.0\x00\x00\x00"   # zelfde lengte, anders schuift de rest van het bestand op


def patch(data: bytes) -> tuple[bytes, int]:
    if data.count(LOOPBACK) == 0:
        raise ValueError("geen '127.0.0.1' in dit bestand")
    out = data.replace(LOOPBACK, ANY)
    if len(out) != len(data):
        raise AssertionError("lengte veranderd")
    return out, data.count(LOOPBACK)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--elf", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    a = ap.parse_args()
    if not a.elf.is_file():
        print(f"2 ontbreekt: {a.elf}")
        return 2
    try:
        data, n = patch(a.elf.read_bytes())
    except ValueError as exc:
        print(f"1 {exc} (al gepatcht of een andere build?)")
        return 1
    a.out.write_bytes(data)
    print(f"0 {n} treffer(s) gepatcht: {a.elf.name} -> {a.out.name} ({len(data)} byte)")
    print(f"  sha256 {hashlib.sha256(data).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
