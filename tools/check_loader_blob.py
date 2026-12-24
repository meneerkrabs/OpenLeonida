#!/usr/bin/env python3
"""Offline VISE-paarcontrole (pip install pyelftools capstone).

--header standaard build/menu_syms.h naast de loader. Gebruik bij uitgifte
--verify-manifest met het vertrouwde manifest van de bouw, nooit --write-manifest.
Exit 0: gelijk; 1: inconsistent; 2: invoer ontbreekt of onleesbaar.
"""
import argparse
import hashlib
import io
import json
import pathlib
import re
import sys
import tempfile

from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from elftools.common.exceptions import ELFError
from elftools.elf.elffile import ELFFile


ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_MENU = ROOT / "LeonidaMenu" / "LeonidaMenu.elf"
DEFAULT_LOADER = ROOT / "LeonidaLoader" / "LeonidaLoader.elf"


def symbol(elf, name):
    table = elf.get_section_by_name('.symtab')
    matches = table.get_symbol_by_name(name) if table else None
    if not matches or len(matches) != 1 or not isinstance(matches[0]['st_shndx'], int):
        raise ValueError(f'{name}: geen uniek gedefinieerd symbool')
    return matches[0]


def mailboxes(elf, menu, header):
    image = ELFFile(io.BytesIO(menu))
    names = ('ol_rpc_box', 'ol_vo_box')
    boxes = {}
    for line in header.decode().splitlines():
        if not line.strip() or line == '#pragma once' or re.fullmatch(r'/\* generated from [^*]+ \*/', line):
            continue
        match = re.fullmatch(r'#define MENU_SYM_(\w+) (0x[\da-fA-F]+)ul', line)
        if not match:
            raise ValueError('onverwachte regel in menu_syms.h')
        name, value = match.groups()
        if name in names:
            obj = symbol(image, name)
            if (name in boxes or obj['st_info']['type'] != 'STT_OBJECT'
                    or not obj['st_size'] or obj['st_value'] != int(value, 16)):
                raise ValueError(f'{name}: header en menusymbool inconsistent')
            boxes[name] = obj['st_value']
    if len(set(boxes.values())) != len(names):
        raise ValueError('mailbox ontbreekt of adressen overlappen')

    # De gepinde x86-64-build berekent beide adressen vanaf dezelfde imagebasis.
    # Geen zoekactie naar losse bytes: de ingebedde ELF bevat die waarden ook.
    fn = symbol(elf, 'bridge_run')
    start, size = fn['st_value'], fn['st_size']
    offsets = list(elf.address_offsets(start, size))
    if len(offsets) != 1 or fn['st_info']['type'] != 'STT_FUNC':
        raise ValueError('ongeldige bridge_run')
    elf.stream.seek(offsets[0])
    decoder = Cs(CS_ARCH_X86, CS_MODE_64)
    addresses = [int(m[1], 16) for _, _, op, args in decoder.disasm_lite(elf.stream.read(size), start)
                 if op == 'lea' and (m := re.fullmatch(r'\w+, \[rdi \+ (0x[0-9a-f]+)\]', args))]
    if addresses[:2] != [boxes[name] for name in names]:
        raise ValueError('mailboxadressen in bridge_run wijken af')
    return boxes


def validate(loader, menu, header):
    elf = ELFFile(io.BytesIO(loader))
    start = symbol(elf, 'menu_elf_start')['st_value']
    end = symbol(elf, 'menu_elf_end')['st_value']
    offsets = list(elf.address_offsets(start, len(menu)))
    if not menu or end - start != len(menu) or len(offsets) != 1:
        raise ValueError('ongeldige blobgrenzen')
    off = offsets[0]
    if loader[off:off + len(menu)] != menu or loader.count(menu) != 1:
        raise ValueError('menublob wijkt af of is dubbel')
    return off, mailboxes(elf, menu, header)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--loader', type=pathlib.Path, default=DEFAULT_LOADER)
    ap.add_argument('--menu', type=pathlib.Path, default=DEFAULT_MENU)
    ap.add_argument('--header', type=pathlib.Path)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument('--write-manifest', type=pathlib.Path)
    mode.add_argument('--verify-manifest', type=pathlib.Path)
    a = ap.parse_args()
    try:
        loader = a.loader.read_bytes()
        menu = a.menu.read_bytes()
        header = (a.header or a.loader.parent / 'build/menu_syms.h').read_bytes()
        off, boxes = validate(loader, menu, header)
        artifacts = {'LeonidaMenu.elf': menu, 'LeonidaLoader.elf': loader,
                     'menu_syms.h': header, 'embedded_menu': loader[off:off + len(menu)]}
        record = {'schema': 1, 'blob_offset': off, 'blob_size': len(menu), 'mailboxes': boxes,
                  'sha256': {k: hashlib.sha256(data).hexdigest() for k, data in artifacts.items()}}
        if a.verify_manifest and json.loads(a.verify_manifest.read_bytes()) != record:
            raise ValueError('bouwmanifest wijkt af')
        if a.write_manifest:
            # Publiceer uitsluitend een volledig gevalideerd paar.
            with tempfile.NamedTemporaryFile(dir=a.write_manifest.parent, delete=False) as tmp:
                tmp.write((json.dumps(record, indent=2, sort_keys=True) + '\n').encode())
            pathlib.Path(tmp.name).replace(a.write_manifest)
        print(f'GELIJK: menublob op {off:#x}; mailboxen {boxes}')
        return 0
    except (ValueError, ELFError) as exc:
        print(exc, file=sys.stderr)
        return 1
    except OSError as exc:
        print(exc, file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
