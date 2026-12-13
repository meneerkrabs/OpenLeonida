"""Evidence helper for the v0.6 ports: every game address a module defines is read back from the v0.6 menu-ELF.

The module sources carry the instruction address of each constant in the define comment. This module decodes
that instruction and compares its immediate with the define, so a shifted hex value in a port is caught even
though a host test only pins what the porter wrote (tools/v06_port.py --verify covers the plain
`mov imm, %edi` dispatcher form; this covers the naked calls and pointer reads that tool skips).
"""
import pathlib
import re
import struct

ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
# (vaddr, file offset, size) of the unpacked v0.6 menu-ELF, the same table tools/v06_port.py uses
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

OPCODE = {'edi': 0xBF, 'eax': 0xB8, 'ecx': 0xB9, 'edx': 0xBA, 'esi': 0xBE}


def elf_bytes(data, vaddr, n):
    for v, off, size in SEGS:
        if v <= vaddr < v + size:
            return data[off + vaddr - v:off + vaddr - v + n]
    raise AssertionError('v0.6 0x%x is outside the menu-ELF segments' % vaddr)


def immediate(data, vaddr, form):
    """imm32 of the instruction at vaddr. form: a register name (mov imm, %reg), 'moffs' (mov %reg, [abs32])
    or ('disp', delta): a disp32 somewhere in the next 16 bytes, the define is that displacement minus delta."""
    code = elf_bytes(data, vaddr, 16)
    if isinstance(form, tuple):
        _, delta = form
        for at in range(len(code) - 3):
            if struct.unpack_from('<I', code, at)[0] == delta[1] if isinstance(delta, tuple) else False:
                return delta[0]
        raise AssertionError('no displacement in %s' % code.hex(' '))
    if form == 'moffs':  # 8b /r with ModRM 0c and SIB 25 (no base): mov %reg, [abs32]
        if code[:3] != b'\x8b\x0c\x25':
            raise AssertionError('expected mov %reg, [abs32] at 0x%x, got %s' % (vaddr, code.hex(' ')))
        return struct.unpack_from('<I', code, 3)[0]
    if code[0] != OPCODE[form]:
        raise AssertionError('expected mov $imm, %%%s at 0x%x, got %s' % (form, vaddr, code.hex(' ')))
    return struct.unpack_from('<I', code, 1)[0]


def define_sources(path):
    return pathlib.Path(path).read_text()


def native_defines(text):
    """(name, value, v0.6 site) of every `#define X 0x..u /* ... v0.6 0xSITE ... */` (dispatcher form, +0x400000)."""
    return [(m.group(1), int(m.group(2), 16), int(m.group(3), 16)) for m in re.finditer(
        r'#define\s+(H_\w+)\s+0x([0-9a-fA-F]+)u\s*/\*.*?v0\.6\s+0x([0-9a-f]+)', text)]


def site_defines(text):
    """(name, value, v0.6 site) of every `#define A_.. 0x..u /* site .text 0xSITE ... */` (no bias)."""
    return [(m.group(1), int(m.group(2), 16), int(m.group(3), 16)) for m in re.finditer(
        r'#define\s+(A_\w+)\s+0x([0-9a-fA-F]+)u\s*/\* site \.text (0x[0-9a-f]+)', text)]


# how the instruction at each naked-call or pointer-read site encodes its address
SITES = {
    0x5b32a: 'edi', 0x12d50: 'edi', 0x6c27d: 'edi', 0x5baf5: 'eax', 0x5ce39: 'eax', 0x5bfd6: 'eax',
    0x31533: 'edi', 0x31965: 'edi', 0x6c2e3: 'moffs', 0x5d082: 'moffs', 0x5d1bc: 'ecx', 0x5d223: 'eax',
    0x5d244: 'eax', 0x5e876: 'eax', 0x5e882: 'eax', 0x318a1: 'eax', 0x318d4: 'eax', 0x6c326: 'eax',
}
# sites that address a field of a table instead of its base: (site, field offset) -> define = disp32 - field
FIELD_SITES = {0x5d09a: 8}  # movq 0xe961810(%r9), %r8: the keys pointer at bucket + 8


def check_module(test, source, data):
    """Every native and site define of `source` matches the v0.6 instruction it cites. Returns how many."""
    text = define_sources(source)
    checked = 0
    for name, value, site in native_defines(text):
        got = immediate(data, site, 'edi') + 0x400000
        test.assertEqual(got, value, '%s: v0.6 0x%x dispatcher immediate + 0x400000' % (name, site))
        checked += 1
    for name, value, site in site_defines(text):
        if site in FIELD_SITES:
            code = elf_bytes(data, site, 16)
            want = value + FIELD_SITES[site]
            test.assertIn(struct.pack('<I', want), code,
                          '%s: displacement %#x (define + field) in the instruction at 0x%x' % (name, want, site))
        else:
            test.assertEqual(immediate(data, site, SITES[site]), value, '%s: v0.6 0x%x' % (name, site))
        checked += 1
    return checked
