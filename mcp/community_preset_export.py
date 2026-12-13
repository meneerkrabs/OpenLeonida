"""Export explicit offline snapshots as v0.6 Community XML, never apply them."""

import argparse
import json
import os
from pathlib import Path
import re
import stat
import tempfile
from xml.etree import ElementTree as ET

if __package__:
    from . import legacy_garage
else:
    import legacy_garage


def fields(data, required, optional=()):
    if not isinstance(data, dict) or not set(required) <= data.keys() or data.keys() - set(required) - set(optional):
        raise ValueError(f'expected object with required fields {", ".join(required)} and optional fields {", ".join(optional)}')


def formatted_hash(value, bits, field, minimum=1):
    if isinstance(value, str) and re.fullmatch(r'0x[0-9a-fA-F]{1,16}', value):
        value = int(value, 16)
    if type(value) is not int or not minimum <= value < 1 << bits:
        raise ValueError(f'{field} must be a {"nonzero " if minimum else ""}{bits}-bit unsigned hash')
    return f'0x{value:0{bits // 4}X}'


def records(value, field, maximum, minimum=0):
    if not isinstance(value, list) or not minimum <= len(value) <= maximum:
        raise ValueError(f'{field} must be a list of {minimum} to {maximum} records')
    return value


def label(value, key):
    if (not isinstance(value, str) or any(ord(c) < 32 or c in '\ufffe\uffff' for c in value)
            or len(value.encode('utf-8')) > 31):
        raise ValueError(f'{key} must be UTF-8 text of at most 31 bytes without control characters')
    return value


def unique_fields(pairs):
    data = {}
    for key, value in pairs:
        if key in data:
            raise ValueError('duplicate JSON field')
        data[key] = value
    return data


def snapshot_xml(kind, source):
    limit = 64 * 1024
    data = source.read(limit + 1)
    if len(data) > limit:
        raise ValueError('snapshot exceeds 64 KiB')
    data = json.loads(data.decode('utf-8'), object_pairs_hook=unique_fields)
    labels = ('name', 'author')
    if kind == 'garage':
        fields(data, ('model', 'neon', 'parts'), labels)
        root = ET.Element('Vehicle', version='1')
    elif kind == 'outfit':
        fields(data, ('model', 'items'), (*labels, 'base'))
        root = ET.Element('Outfit', version='1')
    else:
        fields(data, ('models',), labels)
        root = ET.Element('Favorites', version='1')
    for key in labels:
        if key in data:
            root.set(key, label(data[key], key))
    if kind != 'favorites':
        root.set('model', formatted_hash(data['model'], 64, 'model'))
    if kind == 'garage':
        if type(data['neon']) is not int or not 0 <= data['neon'] <= 10:
            raise ValueError('neon must be an integer from 0 to 10')
        root.set('neon', str(data['neon']))
        for part in records(data['parts'], 'parts', 250):
            ET.SubElement(root, 'Part', hash=formatted_hash(part, 32, 'part'))
    elif kind == 'outfit':
        if 'base' in data:
            root.set('base', formatted_hash(data['base'], 32, 'base', minimum=0))
        for item in records(data['items'], 'items', 255):
            fields(item, ('hash',), ('variant',))
            node = ET.SubElement(root, 'Item', hash=formatted_hash(item['hash'], 32, 'item hash'))
            if 'variant' in item:
                node.set('variant', formatted_hash(item['variant'], 32, 'variant', minimum=0))
    else:
        for model in records(data['models'], 'models', 255, minimum=1):
            ET.SubElement(root, 'Model', hash=formatted_hash(model, 64, 'model'))
    return ET.tostring(root, encoding='utf-8', xml_declaration=True) + b'\n'


def publish(output, xml):
    if not re.fullmatch(r'[A-Za-z0-9_ ()-]{1,120}\.xml', output.name):
        raise ValueError('destination needs a visible .xml basename using ASCII letters, digits, spaces, -, _ or parentheses')
    # Stage a complete file in the existing destination directory. Linking it
    # into place fails atomically if the name is already taken (even a symlink).
    with tempfile.NamedTemporaryFile(dir=output.parent, prefix='.preset-') as staged:
        staged.write(xml)
        staged.flush()
        os.fsync(staged.fileno())
        os.link(staged.name, output, follow_symlinks=False)
        with os.fdopen(os.open(output, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as result:
            if not os.path.samestat(os.fstat(staged.fileno()), os.fstat(result.fileno())) or result.read(len(xml) + 1) != xml:
                raise OSError('export published, but exact destination readback failed')


def main():
    parser = argparse.ArgumentParser(description=__doc__, epilog=(
        'Garage JSON: model, neon, parts. Outfit JSON: model, items [{hash, variant?}], base (optional). '
        'Favorites JSON: models. All accept optional name and author. Hashes are unsigned JSON integers '
        'or 0x-prefixed hex strings. Existing destinations are refused; choose a different output path.'))
    parser.add_argument('kind', choices=('legacy-garage', 'garage', 'outfit', 'favorites'))
    parser.add_argument('source', type=Path, help='local LGR1 backup or JSON snapshot, read only')
    parser.add_argument('output', type=Path, help='new local .xml file; existing files are never replaced')
    parser.add_argument('--slot', type=int, choices=range(1, legacy_garage.SLOTS + 1))
    args = parser.parse_args()
    if (args.kind == 'legacy-garage') != (args.slot is not None):
        parser.error('--slot is required for legacy-garage and not valid for snapshots')
    try:
        with os.fdopen(os.open(args.source, os.O_RDONLY | os.O_NONBLOCK), 'rb') as source:
            if not stat.S_ISREG(os.fstat(source.fileno()).st_mode):
                raise ValueError('source must be a regular file')
            if args.kind == 'legacy-garage':
                slots = legacy_garage.garage_xml(source.read(legacy_garage.FILE_SIZE + 1))
                if args.slot not in slots:
                    raise ValueError(f'legacy garage slot {args.slot} is empty')
                xml = slots[args.slot]
            else:
                xml = snapshot_xml(args.kind, source)
        publish(args.output, xml)
    except FileExistsError:
        parser.exit(1, f'Export refused: destination already exists: {args.output}\n')
    except (OSError, ValueError, RecursionError) as exc:
        parser.exit(1, f'Export refused: {exc}\n')
    print(f'Exported (local file only): {args.output}')


if __name__ == '__main__':
    main()
