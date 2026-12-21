"""Check the Rust object *before* menu.ld discards sections, then the actual link."""
import json
from pathlib import Path
import subprocess
import sys

PAGE = 0x4000
FORBIDDEN = ('.eh_frame', '.gcc_except_table', '.ctors', '.init_array', '.preinit_array')


def inspect(path, kind):
    def require(ok, message):
        if not ok:
            sys.exit(f'{path}: {message}')

    elf, = json.loads(subprocess.check_output([
        'llvm-readobj', '--elf-output-style=JSON', '--file-headers', '--sections',
        '--symbols', '--relocations', '--program-headers', '--dynamic-table', path,
    ]))
    header = elf['ElfHeader']
    require(elf['FileSummary']['Format'] == 'elf64-x86-64', 'expected ELF64 x86-64')
    for row in elf['Sections']:
        section = row['Section']
        name = section['Name']['Name']
        require(not name.startswith(FORBIDDEN), f'unexpected section {name}')
        require(not section['Flags']['Value'] & 0x400, f'TLS section {name}')  # SHF_TLS
    functions = {}
    for row in elf['Symbols']:
        sym = row['Symbol']
        name = sym['Name']['Name']
        require(not name or sym['Section']['Value'], f'undefined symbol {name}')
        if sym['Type']['Name'] == 'Function':
            functions[name] = sym['Value']
    if kind == 'reference':
        require('rust_probe' not in functions, 'baseline already contains rust_probe')
    else:
        require('rust_probe' in functions, 'missing rust_probe function')
    relocs = [r['Relocation']['Type']['Name'] for group in elf['Relocations'] for r in group['Relocs']]
    info = f"{kind}: {path.stat().st_size} B, {header['Ident']['OS/ABI']['Name']}"
    if kind == 'object':
        require(header['Type'].startswith('Relocatable') and not relocs, 'expected relocation-free ET_REL')
        print(f'{info}, no undefined symbols or relocations')
        return 0, 0

    require(header['Type'].startswith('SharedObject'), 'expected ET_DYN')
    require(not any(d['Type'] == 'NEEDED' for d in elf['DynamicSection']), 'library dependency')
    require(header['Entry'] == functions.get('menu_entry'), 'entry is not menu_entry')
    require(all(r == 'R_X86_64_RELATIVE' for r in relocs), 'non-relative relocation')
    segments = [row['ProgramHeader'] for row in elf['ProgramHeaders']]
    require([p['Type']['Name'] for p in segments] == ['PT_LOAD'] * 3 + ['PT_DYNAMIC'], 'unexpected segments')
    loads = segments[:3]
    for p in loads:
        require(p['Alignment'] == PAGE and (p['VirtualAddress'] - p['Offset']) % PAGE == 0,
                'invalid 16 KiB load alignment')
    end = max(p['VirtualAddress'] + p['MemSize'] for p in loads)
    image = (end + PAGE - 1) & -PAGE
    print(f"{info}, entry={header['Entry']:#x}, end={end:#x}, image_size={image:#x}, "
          f"{len(relocs)} relative relocations, rust_probe={functions.get('rust_probe', 'absent')}")
    return image, len(relocs)


if __name__ == '__main__':
    files = list(map(Path, sys.argv[1:]))
    if len(files) == 2:
        inspect(files[0], 'object')
        if inspect(files[1], 'minimal')[1]:
            sys.exit('unexpected dynamic relocation in minimal link')
    elif len(files) == 3 and sys.argv[1] == '--menu':
        if inspect(files[1], 'reference') != inspect(files[2], 'menu'):
            sys.exit('probe changed image_size or relocation count')
    else:
        sys.exit('usage: check.py PROBE.o MINI.elf | --menu REFERENCE.elf MENU.elf')
