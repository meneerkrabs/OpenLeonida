#!/usr/bin/env python3
"""Leest uit de v0.6-menu-ELF welke game-functies een menu-rij aanroept.

De v0.6-menu roept spelfuncties aan via een dispatcher (menu-ELF 0x5c160):
    edi = <game-adres>      de functie
    rsi = &argumenten       wijst naar de argumentbuffer op de stack
    rdx = <aantal slots>    aantal 64-bits lanes
    rcx = &uitvoer          16 of 32 bytes return

Dit script scant een adresbereik op die call sites en noemt het aantal slots en de
argumentbron. Zo kan een rij uit v0.6 één op één naar de port, zonder te gokken en
zonder de console.

De afhandeling zelf staat op menu-ELF 0x5b9cf (movq %rdi, %rax; addq $0x400000, %rax;
callq *%rax): die telt de bias dus zelf. 0x5c160 is een wikkel eromheen die een
gewiste uitvoer meegeeft en out[0] teruggeeft. Beide worden herkend ("via"), want het
crosshair-blok van p46 (FUN_0015c18a, FUN_0015c598) roept 0x5b9cf rechtstreeks aan.

Gebruik:
    python3 tools/v06_port.py --elf <menu.elf> --from 0xa2f0 --to 0xa760
    python3 tools/v06_port.py --elf <menu.elf> --rows docs/v06-worklist.csv
"""
import argparse
import json
import pathlib
import re
import struct
import subprocess

OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
# Ingangen van de native-aanroep: 0x5c160 (wikkel) en 0x5b9cf (de afhandeling zelf). Bij beide is edi het
# game-adres als image-offset, rsi de argumentbuffer, rdx het aantal slots en rcx de uitvoer.
DISPATCH = 0x5C160
DISPATCH_NATIVE = 0x5B9CF
DISPATCHERS = (DISPATCH, DISPATCH_NATIVE)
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


def tsv_names(path):
    """adres -> naam uit onze eigen handler-tabel (kolom 1 en 3)."""
    out = {}
    p = pathlib.Path(path)
    if not p.exists():
        return out
    for line in p.read_text(errors='replace').splitlines():
        if line.startswith('#') or not line.strip():
            continue
        f = line.split('\t')
        if len(f) >= 3 and f[0].startswith('0x'):
            out[int(f[0], 16)] = f[2]
    return out


def disasm(elf, start, stop):
    p = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn',
                        f'--start-address={hex(start)}', f'--stop-address={hex(stop)}', str(elf)],
                       capture_output=True, text=True)
    return p.stdout


def calls(text, names):
    """Haal per dispatcher-call het game-adres, het aantal slots en de context op."""
    lines = [l for l in text.splitlines() if re.match(r'\s+[0-9a-f]+:', l)]
    out = []
    for i, line in enumerate(lines):
        m = re.search(r'callq?\s+0x([0-9a-f]+)', line)
        if not m or int(m.group(1), 16) not in DISPATCHERS:
            continue
        via = int(m.group(1), 16)
        addr = slots = None
        window = lines[max(0, i - 14):i]
        # edi en rdx zijn caller-saved: na een eerdere call zeggen ze niets meer over deze aanroep. Bij de
        # rechtstreekse vorm (0x5b9cf) komt het slot-aantal vaak uit een register (.text 0xa3ce: movl %r13d, %edx),
        # en zonder deze afkapping kreeg die aanroep het aantal van de vorige (pushq $0x3 van 0xa3b4).
        earlier = [j for j, w in enumerate(window) if re.match(r'\s+[0-9a-f]+:\s+callq?\s', w)]
        if earlier:
            window = window[earlier[-1] + 1:]
        for w in window:
            m2 = re.search(r'movl?\s+\$0x([0-9a-f]+),\s*%edi', w)
            if m2:
                addr = int(m2.group(1), 16)
            m3 = re.search(r'pushq\s+\$0x([0-9a-f]+)', w)
            if m3:
                slots = int(m3.group(1), 16)
            elif re.search(r'xorl?\s+%edx,\s*%edx', w):
                slots = 0  # FUN_0015c598 .text 0x5c5be: PLAYER_PED_ID zonder argumenten
        if addr is None:
            continue
        at = re.search(r'\s+([0-9a-f]+):', line)
        # de tabel voert het runtime-adres, de immediate is de image-offset: bias erbij
        out.append({'call_at': '0x' + (at.group(1) if at else '?'),
                    'via': '0x%x' % via,
                    'game': '0x%x' % addr,
                    'name': names.get(addr + BIAS, '') or names.get(addr, ''),
                    'slots': slots})
    return out


def floats_at(elf_bytes, vas):
    out = {}
    for va in vas:
        b = read_vaddr(elf_bytes, va, 4)
        if b and len(b) == 4:
            out['0x%x' % va] = struct.unpack('<f', b)[0]
    return out


# De naakte aanroep: `movl $imm, %eax` meteen gevolgd door `callq *%rax` of `jmpq *%rax` (.text 0x9c21a en 0x8cecd:
# 0x411500 en 0x2b2b600 van Self > Stance "Crouch"; 0x5baf5: 0xaccc70). De immediate is daar het runtime-adres:
# er is geen dispatcher die 0x400000 optelt. De regel staat op zijn eigen regel in de objdump-uitvoer.
NAKED_CALL = re.compile(r'movl\s+\$0x([0-9a-f]+),\s*%eax[^\n]*\n\s+[0-9a-f]+:\s+(?:callq?|jmpq?)\s+\*%rax')


def verify_source(path, elf, names):
    """Controleer elke #define ... 0x<waarde> met een 'v0.6 0x<offset>'-comment tegen de ELF.

    Leest de instructie op die offset en vergelijkt de immediate met de define. Zo komt een
    verschoven hexwaarde niet door de tests heen: de test pint dan wel iets, maar het
    verkeerde iets. Twee aanroepvormen:
      dispatcher  mov $imm, %edi  -> de immediate is een image-offset, de define is imm + 0x400000
      naakt       mov $imm, %eax; callq/jmpq *%rax  -> de immediate is het adres, de define is imm zonder bias
    """
    text = disasm(pathlib.Path(elf), 0, 0)  # niet gebruikt, alleen voor de interface
    data = pathlib.Path(elf).read_bytes()
    bad = []
    for line in pathlib.Path(path).read_text().splitlines():
        m = re.match(r'\s*#define\s+(\w+)\s+0x([0-9a-fA-F]+)u?\b(.*)$', line)
        if not m:
            continue
        name, val = m.group(1), int(m.group(2), 16)
        off = re.search(r'(?:v0\.6|@)\s*0x([0-9a-f]{3,7})\b', m.group(3))
        if not off:
            continue
        va = int(off.group(1), 16)
        body = disasm(pathlib.Path(elf), va, va + 8)
        imm = re.search(r'movl?\s+\$0x([0-9a-f]+),\s*%(edi|esi|edx)', body)
        if not imm:
            # Naakte aanroep (twee instructies, dus een breder venster). Wie hier de bias optelt, roept
            # midden in een andere functie aan: 0x9856f0 + 0x400000 is SIMD-rekenwerk, geen functie.
            naked = NAKED_CALL.search(disasm(pathlib.Path(elf), va, va + 24))
            if not naked:
                continue                  # geen immediate: andere aanroepvorm, niet te toetsen
            real = int(naked.group(1), 16)
        else:
            # De v0.6-dispatcher krijgt het adres met een andere image-bias dan onze
            # fx_native: GET_ENTITY_COORDS is daar 0x6b5d2e0 en bij ons 0x6f5d2e0, verschil
            # 0x400000. Vergelijk daarom met de bias erbij.
            real = int(imm.group(1), 16) + BIAS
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
    args = ap.parse_args()

    if args.verify:
        bad = verify_source(args.verify, args.elf, {})
        print(json.dumps({'checked': args.verify, 'mismatches': bad}, indent=2))
        return

    elf = pathlib.Path(args.elf)
    data = elf.read_bytes()
    names = tsv_names(args.tsv)
    text = disasm(elf, int(args.start, 16), int(args.stop, 16))
    found = calls(text, names)

    # rodata-constanten die in het bereik worden geladen, als float weergegeven
    imms = sorted({int(m, 16) for m in re.findall(r'#\s*0x([0-9a-f]{6,8})\b', text)})
    fl = floats_at(data, [a for a in imms if a < 0x8000000 and names.get(a) is None][:12])

    print(json.dumps({'range': [args.start, args.stop], 'calls': found,
                      'constants_as_float': fl}, indent=2))


if __name__ == '__main__':
    main()
