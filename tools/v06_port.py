#!/usr/bin/env python3
"""Leest uit de v0.6-menu-ELF welke game-functies een menu-rij aanroept.

Het v0.6-menu gebruikt de dispatcher 0x5b9cf, direct of via de wrapper 0x5c160:
    edi = <game-adres>      de functie
    rsi = &argumenten       wijst naar de argumentbuffer op de stack
    rdx = <aantal slots>    aantal 64-bits lanes
    rcx = &uitvoer          16 of 32 bytes return

Dit script scant een adresbereik op die call sites en noemt het aantal slots en de
argumentbron. Zo kan een rij uit v0.6 één op één naar de port, zonder te gokken en
zonder de console.

Gebruik:
    python3 tools/v06_port.py --elf <menu.elf> --from 0xa2f0 --to 0xa760
    python3 tools/v06_port.py --elf <menu.elf> --verify LeonidaMenu/src/consumables_effects.c
"""
import argparse
from collections import Counter
import csv
import json
import pathlib
import re
import struct
import subprocess

OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
DISPATCH = (0x5C160, 0x5B9CF)  # wrapper and direct dispatcher entry
# Verschil tussen het adres dat de v0.6-dispatcher krijgt en het adres dat onze
# fx_native gebruikt. Gemeten aan GET_ENTITY_COORDS (0x6b5d2e0 tegen 0x6f5d2e0) en
# GET_VEHICLE_PED_IS_IN (0x6aeeb50 tegen 0x6eeeb50).
BIAS = 0x400000

# Segmenten van de uitgepakte v0.6-menu-ELF (vaddr, file offset, filesz).
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]


def read_vaddr(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]
    return None


def candidates(handlers, native_table):
    """Only a unique, aligned PS5 address + hash pair in both inputs is a candidate.

    Never bind by label or substitute a VISE RVA; a match says nothing about ABI or effects.
    """
    with pathlib.Path(handlers).open(encoding='utf-8') as stream:
        pairs = [(r[0], r[1]) for r in csv.reader(stream, delimiter='\t') if r and not r[0].startswith('#')]
    with pathlib.Path(native_table).open(encoding='utf-8') as stream:
        entries = [(r['ps5_handler'], r['joaat-hash'], r['naam'])
                   for r in csv.DictReader(stream, delimiter='\t') if r['ps5_handler']]
    addresses = Counter(a for a, _ in pairs)
    addresses.update(a for a, _, _ in entries)
    hashes = Counter(h for _, h in pairs)
    hashes.update(h for _, h, _ in entries)
    registered = set(pairs)
    return {int(a, 16): (h, name) for a, h, name in entries
            if (a, h) in registered and addresses[a] == hashes[h] == 2 and int(a, 16) % 16 == 0}


def disasm(elf, start, stop):
    p = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn',
                        f'--start-address={hex(start)}', f'--stop-address={hex(stop)}', str(elf)],
                       capture_output=True, text=True, check=True)
    return p.stdout


def calls(text, candidates):
    """Haal per dispatcher-call het game-adres, het aantal slots en de context op."""
    lines = [l for l in text.splitlines() if re.match(r'\s+[0-9a-f]+:', l)]
    out = []
    for i, line in enumerate(lines):
        m = re.search(r'callq?\s+0x([0-9a-f]+)', line)
        if not m or int(m.group(1), 16) not in DISPATCH:
            continue
        addr = slots = None
        window = lines[max(0, i - 14):i]
        for j, w in enumerate(window):
            if re.search(r'\bcallq?\s+', w):
                addr = slots = None  # never borrow registers from a previous call
                continue
            m2 = re.search(r'movl?\s+\$0x([0-9a-f]+),\s*%edi', w)
            if m2:
                addr = int(m2.group(1), 16)
            m3 = re.search(r'pushq\s+\$0x([0-9a-f]+)', w)
            if m3 and j + 1 < len(window) and re.search(r'popq\s+%rdx\b', window[j + 1]):
                slots = int(m3.group(1), 16)
            if re.search(r'xorl\s+%edx,\s*%edx', w):
                slots = 0
        if addr is None:
            continue
        at = re.search(r'\s+([0-9a-f]+):', line)
        handler = addr + BIAS
        key, name = candidates.get(handler, (None, ''))
        out.append({'call_at': '0x' + (at.group(1) if at else '?'),
                    'game': '0x%x' % addr,
                    'via': hex(int(m.group(1), 16)),
                    'handler': hex(handler), 'hash': key, 'name': name,
                    'binding': 'candidate' if key else 'unresolved',
                    'slots': slots})
    return out


def floats_at(elf_bytes, vas):
    out = {}
    for va in vas:
        b = read_vaddr(elf_bytes, va, 4)
        if b and len(b) == 4:
            out['0x%x' % va] = struct.unpack('<f', b)[0]
    return out


def verify_source(path, elf, names, checked=None):
    """Controleer elke #define ... 0x<waarde> met een 'v0.6 0x<offset>'-comment tegen de ELF.

    Leest de instructie op die offset en vergelijkt de immediate met de define. Zo komt een
    verschoven hexwaarde niet door de tests heen: de test pint dan wel iets, maar het
    verkeerde iets.
    """
    bad = []
    for line in pathlib.Path(path).read_text().splitlines():
        m = re.match(r'\s*#define\s+(\w+)\s+(?:UINT64_C\()?0x([0-9a-fA-F]+)u?\b(.*)$', line)
        if not m:
            continue
        name, val = m.group(1), int(m.group(2), 16)
        off = re.search(r'(?:v0\.6|@)\s*0x([0-9a-f]{3,7})\b', m.group(3))
        if not off and name.startswith('CONS_NATIVE_'):
            off = re.search(r'@ (?:\.text|FUN_[0-9a-f]+) (0x[0-9a-f]+)', m.group(3))
        if not off:
            continue
        va = int(off.group(1), 16)
        body = disasm(pathlib.Path(elf), va, va + 8)
        imm = re.search(r'movl?\s+\$0x([0-9a-f]+),\s*%(edi|esi|edx)', body)
        if not imm:
            continue                      # geen immediate: andere aanroepvorm, niet te toetsen
        # De v0.6-dispatcher krijgt het adres met een andere image-bias dan onze
        # fx_native: GET_ENTITY_COORDS is daar 0x6b5d2e0 en bij ons 0x6f5d2e0, verschil
        # 0x400000. Vergelijk daarom met de bias erbij.
        real = int(imm.group(1), 16) + BIAS
        if checked is not None:
            checked.append(name)
        if real != val:
            bad.append({'define': name, 'bron': '0x%x' % val, 'binary': '0x%x' % real,
                        'offset': '0x%x' % va})
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--elf', required=True)
    ap.add_argument('--from', dest='start', default='0')
    ap.add_argument('--to', dest='stop', default='0')
    ap.add_argument('--verify', default='', help='bronbestand met #define ... v0.6 0x.. comments')
    ap.add_argument('--tsv', default=str(pathlib.Path(__file__).resolve().parent.parent /
                                         'tools/game/native_handlers.tsv'))
    ap.add_argument('--native-table', default=pathlib.Path(__file__).parent / 'romp/sdk-native-table/data/native_table.tsv')
    args = ap.parse_args()

    if args.verify:
        sites = []
        bad = verify_source(args.verify, args.elf, {}, sites)
        print(json.dumps({'checked': args.verify, 'sites': sites, 'mismatches': bad}, indent=2))
        return

    elf = pathlib.Path(args.elf)
    data = elf.read_bytes()
    bindings = candidates(args.tsv, args.native_table)
    text = disasm(elf, int(args.start, 16), int(args.stop, 16))
    found = calls(text, bindings)

    # rodata-constanten die in het bereik worden geladen, als float weergegeven
    imms = sorted({int(m, 16) for m in re.findall(r'#\s*0x([0-9a-f]{6,8})\b', text)})
    fl = floats_at(data, [a for a in imms if a < 0x8000000 and a + BIAS not in bindings][:12])

    print(json.dumps({'range': [args.start, args.stop], 'calls': found,
                      'constants_as_float': fl}, indent=2))


if __name__ == '__main__':
    main()
