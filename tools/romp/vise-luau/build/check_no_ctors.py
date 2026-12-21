#!/usr/bin/env python3
"""Reject CRT startup dependencies in unstripped ELF64-LE menu/loader links."""
from collections import namedtuple
from pathlib import Path
import struct
import sys

SECTION = struct.Struct('<IIQQQQIIQQ')
Section = namedtuple('Section', 'name type flags addr offset size link info align entsize')
SHT_SYMTAB, SHT_RELA, SHT_REL, SHT_DYNSYM, SHT_RELR = 2, 4, 9, 11, 19
ARRAYS = ('.ctors', '.init_array', '.preinit_array')
PREFIXES = ('_GLOBAL__sub_I_', '__cxx_global_var_init')


def check(path):
    elf = path.read_bytes()
    if elf[:6] != b'\x7fELF\x02\x01' or struct.unpack_from('<H', elf, 16)[0] not in (2, 3):
        raise ValueError('expected a linked ELF64 little-endian file')
    shoff, stride, count, names = struct.unpack_from('<Q10xHHH', elf, 40)
    if stride != SECTION.size or not count or not names:
        raise ValueError('missing or unsupported section table')
    sections = [Section(*SECTION.unpack_from(elf, shoff + i * stride)) for i in range(count)]

    def data(section):
        end = section.offset + section.size
        if end > len(elf):
            raise ValueError('truncated section')
        return elf[section.offset:end]

    def string(table, offset):
        return table[offset:table.index(b'\0', offset)].decode('utf-8', 'replace')

    if not any(s.type == SHT_SYMTAB and s.size for s in sections):
        raise ValueError('missing .symtab: run before stripping local symbols')
    strings = data(sections[names])
    symbols = set()
    relocations = set()
    for s in sections:
        if s.type in (SHT_SYMTAB, SHT_DYNSYM):
            table = data(sections[s.link])
            for offset, value in struct.iter_unpack('<I4xQ8x', data(s)):
                name = string(table, offset)
                if name.startswith(PREFIXES):
                    symbols.add((name, value))
        elif s.type in (SHT_RELA, SHT_REL):
            # With RELA the on-disk pointer can be all zero even for a real ctor.
            fmt = '<QQ8x' if s.type == SHT_RELA else '<QQ'
            for address, info in struct.iter_unpack(fmt, data(s)):
                if info & 0xffffffff:  # skip R_*_NONE
                    relocations.add(address)

    slots: dict[str, int] = {key: 0 for key in ARRAYS}
    problems = [name for name, _ in sorted(symbols)]
    for s in sections:
        name = string(strings, s.name)
        base = next((key for key in ARRAYS if name == key or name.startswith(key + '.')), None)
        if base is None or not s.size:
            continue
        if s.size % 8:
            raise ValueError(f'{name}: invalid pointer array size {s.size}')
        if any(r.type == SHT_RELR and r.size for r in sections):
            raise ValueError(f'{name}: packed RELR relocations not supported')
        slots[base] += s.size // 8
        nonzero = sum(ptr != 0 for ptr, in struct.iter_unpack('<Q', data(s)))
        relocated = sum(s.addr <= addr < s.addr + s.size for addr in relocations)
        if nonzero or relocated:
            problems.append(f'{name}: {nonzero} nonzero, {relocated} relocated')

    counts = [f'{name}={n}' for name, n in slots.items()]
    counts += [f'{p}={sum(name.startswith(p) for name, _ in symbols)}' for p in PREFIXES]
    print(f'{path.name}: ' + ', '.join(counts), flush=True)
    if problems:
        raise ValueError('static initialization requires CRT startup: ' + '; '.join(problems))


if __name__ == '__main__':
    if not sys.argv[1:]:
        sys.exit('usage: check_no_ctors.py ELF [ELF ...]')
    failed = False
    for filename in sys.argv[1:]:
        try:
            check(Path(filename))
        except (OSError, ValueError, IndexError, struct.error) as error:
            print(f'{filename}: {error}', file=sys.stderr)
            failed = True
    sys.exit(int(failed))
