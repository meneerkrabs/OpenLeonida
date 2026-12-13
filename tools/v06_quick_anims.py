#!/usr/bin/env python3
"""Recover the 67 Leonida v0.6 Quick animation presets (label, group, dictionary) from the v0.6 binaries.

Read-only, standard library only. Sources:

* v0.6 menu ELF, embedded Quick table at vaddr 0xbda30 (file offset +0x1000): 67 records of 16 bytes
  `{u32 dict_key, u8 group, 3 pad, u64 label_vaddr}`. The v0.6 action handler (menu vaddr 0x1cd8a..0x1cdae)
  indexes it with `arg - 16` and passes `dict_key` with clip 0 to the animation request.
* v0.6 loader ELF, embedded `anims.bin` (magic `LAN1`): a tree of 32-byte nodes
  `{u32 first_child_or_key, u32 child_count, char name[24]}`. A node without children is a dictionary and its
  first field is the key. The dictionary name is the path below the category joined with `@`; a leaf written
  in square brackets (`[base]`) stands for the parent path itself.

A dictionary name is accepted only when joaat(name) equals the key from the menu table, so every string in the
output is proven by its hash. The clip is NOT stored anywhere: v0.6 passes clip 0 and resolves it after the
dictionary has loaded (FUN_00172ea3, menu vaddr 0x72ea3): `base` (0x44e21c90) when the dictionary has that
clip, otherwise the first clip of the dictionary.

  python3 tools/v06_quick_anims.py                       # writes parity/v06/quick-anims.json
  python3 tools/v06_quick_anims.py --emit-c FILE         # also writes the C table
  python3 tools/v06_quick_anims.py --check               # compares with the committed json, writes nothing
"""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
MENU = Path.home() / '.hermes/cache/scratch/rea-parity/leonida06-menu.elf'
LOADER = Path.home() / '.local/share/gta6-ship/dl/LeonidaMenu_v0.6/LeonidaMenu_v0.6/LeonidaLoader_v0.6.elf'
OUT = REPO / 'parity/v06/quick-anims.json'
QUICK_VADDR, QUICK_COUNT, DATA_DELTA = 0xBDA30, 67, 0x1000
GROUPS = ('Dances', 'Strip club', 'Sexy', 'Gestures', 'Fun')
GROUP_ARGS = (0x100000, 0x100001, 0x100002, 0x100003, 0x100004)
DEFAULT_CLIP = 'base'


def joaat(text):
    """Jenkins one-at-a-time over the ASCII-lowercased name: v0.6 menu vaddr 0x669bf + finaliser at 0x2197a."""
    h = 0
    for c in text.encode('latin1'):
        if 0x41 <= c <= 0x5A:
            c += 0x20
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def cstr(data, vaddr):
    start = vaddr + DATA_DELTA
    return data[start:data.index(b'\0', start)].decode('utf-8')


def quick_table(menu):
    if not menu.startswith(b'\x7fELF\x02\x01'):
        raise ValueError('menu: not an ELF64 LE file')
    rows = []
    for i in range(QUICK_COUNT):
        key, group, label = struct.unpack_from('<IB3xQ', menu, QUICK_VADDR + DATA_DELTA + i * 16)
        if group >= len(GROUPS) or not key:
            raise ValueError(f'quick record {i}: unexpected group {group} / key {key:#x}')
        rows.append((i, key, group, cstr(menu, label)))
    return rows


def dictionaries(loader):
    """key -> list of dictionary names found in the loader's LAN1 tree."""
    base = loader.find(b'LAN1')
    if base < 0 or loader.find(b'LAN1', base + 1) >= 0:
        raise ValueError('loader: expected exactly one LAN1 block')
    _, version, count, nodes_at, _, _, _, total = struct.unpack_from('<4sIIIIIII', loader, base)
    if version != 1 or nodes_at != 0x40 or nodes_at + count * 32 > total:
        raise ValueError('loader: unexpected LAN1 header')
    nodes = [struct.unpack_from('<II24s', loader, base + nodes_at + i * 32) for i in range(count)]
    parent = {}
    for i, (first, children, _) in enumerate(nodes):
        for child in range(first, first + children) if children else ():
            if child >= count or child in parent:
                raise ValueError(f'loader: LAN1 node {child} has two parents')
            parent[child] = i
    found = {}
    for i, (key, children, _) in enumerate(nodes):
        if children:
            continue
        parts, node = [], i
        while node is not None:
            parts.append(nodes[node][2].split(b'\0')[0].decode('latin1'))
            node = parent.get(node)
        parts.reverse()
        if parts[-1].startswith('[') and parts[-1].endswith(']'):
            parts.pop()
        found.setdefault(key, []).append((parts[0], '@'.join(parts[1:])))
    return found


def recover(menu_path, loader_path):
    menu, loader = Path(menu_path).read_bytes(), Path(loader_path).read_bytes()
    names = dictionaries(loader)
    presets, rows = [], {g: 0 for g in range(len(GROUPS))}
    for group in range(len(GROUPS)):
        for index, key, record_group, label in quick_table(menu):
            if record_group != group:
                continue
            hits = [(cat, name) for cat, name in names.get(key, ()) if joaat(name) == key]
            if len({name for _, name in hits}) != 1:
                raise ValueError(f'quick record {index} ({label}): {len(hits)} proven names for {key:#010x}')
            presets.append({
                'group': group, 'group_label': GROUPS[group], 'row': rows[group], 'v06_index': index,
                'v06_action': 53, 'v06_arg': index + 16, 'label': label,
                'dict_hash': f'0x{key:08x}', 'dict': hits[0][1], 'catalog_category': hits[0][0],
                'clip': DEFAULT_CLIP, 'clip_hash': f'0x{joaat(DEFAULT_CLIP):08x}',
                'clip_rule': 'v0.6 passes clip 0; resolved at run time: base if the dictionary has it, else its first clip',
            })
            rows[group] += 1
    return {
        'source': {
            'menu_sha256': hashlib.sha256(menu).hexdigest(), 'loader_sha256': hashlib.sha256(loader).hexdigest(),
            'quick_table_vaddr': f'0x{QUICK_VADDR:x}', 'record': '{u32 dict_key, u8 group, 3 pad, u64 label}',
            'v06_page': 63, 'v06_group_args': list(GROUP_ARGS),
            'hash': 'joaat of the lowercased name (v0.6 0x669bf / 0x2197a); proven per row against the menu key',
        },
        'groups': [{'group': g, 'label': GROUPS[g], 'v06_arg': GROUP_ARGS[g], 'rows': rows[g]} for g in rows],
        'presets': presets,
    }


def emit_c(doc):
    starts, n = [], 0
    for group in doc['groups']:
        starts.append(n)
        n += group['rows']
    starts.append(n)
    lines = [
        '/* GENERATED by tools/v06_quick_anims.py from parity/v06/quick-anims.json. Do not edit by hand.',
        ' *',
        ' * Leonida v0.6 Quick animation presets in the order of the open menu pages 54..58 (Dances, Strip club, Sexy,',
        ' * Gestures, Fun). Evidence per row: dict_hash is the u32 key of the v0.6 menu table at vaddr 0xbda30',
        ' * (record v06_index); the dict string is the anims.bin (LAN1) path of the v0.6 loader whose joaat equals',
        ' * that key. v0.6 stores no clip for these rows: it passes clip 0 and picks "base" (0x44e21c90) when the',
        ' * loaded dictionary has it, otherwise the first clip (FUN_00172ea3, menu vaddr 0x72ea3). */',
        '#include "anim_effects.h"',
        '',
        f'const AnimPreset kAnimPresets[ANIM_PRESET_COUNT] = {{',
    ]
    for p in doc['presets']:
        label = p['label'].replace('\\', '\\\\').replace('"', '\\"')
        lines.append(f'    {{{p["group"]}, {p["v06_index"]}, {p["dict_hash"]}u, "{label}",\n     "{p["dict"]}"}},')
    lines += ['};', '',
              '/* First table index of each group, plus the total as terminator. */',
              'const uint8_t kAnimPresetStart[ANIM_PRESET_GROUPS + 1] = {' + ', '.join(map(str, starts)) + '};', '']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--menu', type=Path, default=MENU)
    parser.add_argument('--loader', type=Path, default=LOADER)
    parser.add_argument('--out', type=Path, default=OUT)
    parser.add_argument('--emit-c', type=Path)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    try:
        doc = recover(args.menu, args.loader)
    except (OSError, ValueError, struct.error) as error:
        print(f'v06_quick_anims: {error}', file=sys.stderr)
        return 1
    text = json.dumps(doc, indent=1, ensure_ascii=False) + '\n'
    if args.check:
        same = args.out.is_file() and args.out.read_text() == text
        print('quick-anims.json is current' if same else 'quick-anims.json differs from the binaries')
        return 0 if same else 1
    args.out.write_text(text)
    if args.emit_c:
        args.emit_c.write_text(emit_c(doc))
    print(f'{len(doc["presets"])} presets -> {args.out}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
