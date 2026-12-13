"""Offline migration of Leonida v0.6 LGR1 garage backups to Garage XML."""

import argparse
import struct
from pathlib import Path
from xml.etree import ElementTree as ET

HEADER = struct.Struct('<4sHHII')
SLOT_HEADER = struct.Struct('<QHB')
SLOTS = 10
SLOT_SIZE = 1016
MAX_PARTS = 250
FILE_SIZE = HEADER.size + SLOTS * SLOT_SIZE


def garage_xml(data: bytes) -> dict[int, bytes]:
    """Return XML by one-based slot number. Never modify the original save."""
    if len(data) != FILE_SIZE:
        raise ValueError(f'expected a {FILE_SIZE}-byte garage.cfg')
    magic, version, slots, expected, max_parts = HEADER.unpack_from(data)
    if (magic, version, slots, max_parts) != (b'LGR1', 1, SLOTS, MAX_PARTS):
        raise ValueError('unsupported LGR1 header')
    checksum = 0x811C9DC5
    for value in data[HEADER.size:]:
        checksum = ((checksum ^ value) * 0x1000193) & 0xFFFFFFFF
    if checksum != expected:
        raise ValueError('LGR1 checksum mismatch')

    result = {}
    for slot in range(1, SLOTS + 1):
        start = HEADER.size + (slot - 1) * SLOT_SIZE
        model, count, neon = SLOT_HEADER.unpack_from(data, start)
        if count > MAX_PARTS or neon > 10:
            raise ValueError(f'invalid part count or neon value in slot {slot}')
        if model == 0:
            continue
        parts = struct.unpack_from(f'<{count}I', data, start + 16)
        if 0 in parts:
            raise ValueError(f'zero part hash in occupied slot {slot}')
        root = ET.Element('Vehicle', version='1', name=f'Recovered garage slot {slot}',
                          model=f'0x{model:016X}', neon=str(neon))
        for part in parts:
            ET.SubElement(root, 'Part', hash=f'0x{part:08X}')
        result[slot] = ET.tostring(root, encoding='utf-8', xml_declaration=True) + b'\n'
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('backup', type=Path, help='local garage.cfg backup')
    parser.add_argument('output', type=Path, help='new directory; must not exist')
    args = parser.parse_args()
    try:
        with args.backup.open('rb') as source:
            records = garage_xml(source.read(FILE_SIZE + 1))
        if not records:
            print('No occupied slots; nothing exported.')
            return
        args.output.mkdir()
        for slot, xml in records.items():
            path = args.output / f'recovered-garage-slot-{slot}.xml'
            with path.open('xb') as destination:
                destination.write(xml)
            print(path)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
