#!/usr/bin/env python3
"""Compile an offline v0.6 LSP1 spawn.bin into a Spooner catalog include."""
import argparse
import struct
from pathlib import Path


def label(raw, cap):
    value = raw.split(b'\0', 1)[0][:cap]
    if not value or any(not 32 <= c <= 126 for c in value):
        raise ValueError('empty or non-ASCII label')
    # The GFx row renderer embeds labels in HTML, then this generator embeds them in C.
    html = value.decode('ascii').replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
    return '"' + ''.join(c if c not in '"\\?' else '\\%03o' % ord(c) for c in html) + '"'


def convert(data):
    # v0.6 .text 0x6c11..0x6cdd: 64-byte header, magic/version, 1..256 groups, stride 48.
    if len(data) < 64:
        raise ValueError('truncated LSP1 header')
    magic, version, _, nc, co, np, po, stride = struct.unpack_from('<8I', data)
    if (magic, version, stride) != (0x3150534c, 1, 48) or not 1 <= nc <= 256:
        raise ValueError('unsupported LSP1 header')
    if not (64 <= co <= co + nc * 32 <= po <= po + np * 48 <= len(data)) or not 1 <= np < 2**31:
        raise ValueError('invalid LSP1 section extents')
    categories = []
    for i in range(nc):
        # v0.6 .text 0x6d05, 0x7157..0x7194, 0xa08ab.
        first, count, name = struct.unpack_from('<II24s', data, co + i * 32)
        if first + count > np:
            raise ValueError('category extends beyond object table')
        categories.append(f'    {{{label(name, 24)}, {first}, {count}}},')
    props = []
    for i in range(np):
        # v0.6 .text 0xa0f82..0xa0fa3, 0x64c41 and 0x9095..0x90bd.
        model, name = struct.unpack_from('<Q40s', data, po + i * 48)
        if not model:
            raise ValueError('zero object model')
        if name.startswith(b'prop_am_'):
            name = name[8:]
        props.append(f'    {{UINT64_C(0x{model:016x}), {label(name, 27)}}},')
    return ('/* Generated from local v0.6 LSP1; do not edit. */\n'
            'static const CatalogCategory kCategories[] = {\n' + '\n'.join(categories) + '\n};\n'
            'static const CatalogObject kObjects[] = {\n' + '\n'.join(props) + '\n};\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source', type=Path)
    ap.add_argument('destination', type=Path)
    args = ap.parse_args()
    try:
        if args.source.resolve() == args.destination.resolve():
            raise ValueError('source and destination must differ')
        if args.source.stat().st_size > 32 * 1024 * 1024:
            raise ValueError('file exceeds offline import limit')
        result = convert(args.source.read_bytes())
    except (OSError, ValueError) as exc:
        ap.error(str(exc))
    args.destination.write_text(result, encoding='ascii')


if __name__ == '__main__':
    main()
