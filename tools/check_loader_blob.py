#!/usr/bin/env python3
"""Controleer of een loader de actuele menubuild bevat.

De loader draagt de menu-ELF letterlijk in zijn .rodata (source/menu_blob.S,
.incbin MENU_ELF). Een loader met een oude blob start dus een oude menu, hoe
vers de loader zelf ook is. Dit script zoekt de blob in de loader en vergelijkt
hem byte voor byte met de menubuild.

Gebruik:
    python3 tools/check_loader_blob.py                     # nieuwste van beide
    python3 tools/check_loader_blob.py --loader X --menu Y

Exitcodes: 0 = gelijk, 1 = ongelijk of niet gevonden, 2 = bestand ontbreekt.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_MENU = ROOT / "LeonidaMenu" / "LeonidaMenu.elf"
DEFAULT_LOADER = ROOT / "LeonidaLoader" / "LeonidaLoader.elf"


def find_blob(loader: bytes, menu: bytes) -> int:
    """Offset van de menu-ELF in de loader, of -1.

    Het eerste blok van 48 byte is genoeg om uniek te zijn (ELF-header plus
    program header-tabel), en een tweede treffer wordt als twijfel gemeld.
    """
    probe = menu[:48]
    first = loader.find(probe)
    if first < 0:
        return -1
    if loader.find(probe, first + 1) >= 0:
        print("let op: het blob-begin komt meer dan eens voor", file=sys.stderr)
    return first


def check(loader_path: pathlib.Path, menu_path: pathlib.Path) -> int:
    if not loader_path.is_file():
        print(f"2 loader ontbreekt: {loader_path}")
        return 2
    if not menu_path.is_file():
        print(f"2 menu ontbreekt: {menu_path}")
        return 2
    loader = loader_path.read_bytes()
    menu = menu_path.read_bytes()
    off = find_blob(loader, menu)
    print(f"loader {loader_path.name}  {len(loader)} byte  sha256 {hashlib.sha256(loader).hexdigest()[:16]}")
    print(f"menu   {menu_path.name}    {len(menu)} byte  sha256 {hashlib.sha256(menu).hexdigest()[:16]}")
    if off < 0:
        print("1 blob NIET gevonden: deze loader bevat geen menu-ELF die op de build lijkt")
        return 1
    blob = loader[off:off + len(menu)]
    same = blob == menu
    print(f"blob op offset 0x{off:x}, {len(blob)} byte, sha256 {hashlib.sha256(blob).hexdigest()[:16]}")
    if same:
        print("0 GELIJK: de loader draagt precies deze menubuild")
        return 0
    diff = next((i for i, (a, b) in enumerate(zip(blob, menu)) if a != b), None)
    print(f"1 ONGELIJK: eerste verschil op byte 0x{diff:x}" if diff is not None else "1 ONGELIJK: lengte wijkt af")
    return 1


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", type=pathlib.Path, default=DEFAULT_LOADER)
    ap.add_argument("--menu", type=pathlib.Path, default=DEFAULT_MENU)
    a = ap.parse_args()
    return check(a.loader, a.menu)


if __name__ == "__main__":
    sys.exit(main())
