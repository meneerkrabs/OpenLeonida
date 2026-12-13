#!/usr/bin/env python3
"""Refreshes the Places tables in LeonidaMenu/src/tables/decoded.c (kPlaceText, kPlaces, kPlaceCats) from the
Leonida v0.6 place records. OpenLeonida's tables were decoded from an older build (48 categories, 1550 rows); v0.6
has 50 categories and 1563 rows. Same layout (types.h): PlaceRow {x, y, z, heading, text_offset, label_hash,
secondary_label_hash, unknown}; CategoryRow {text_offset, first, count, label_hash}.

Blob layout, as in the decoded table: one NUL-terminated fallback string per record (name, then ' ' + suffix when the
record has one), then the suffix strings, then the category names.

usage: tools/gen_places_v06.py <v06-dynamic-teleports.json> <decoded.c>
"""
import json, re, struct, sys

NONE_HEADING = 1e9


def fix(s):
    try:
        return s.encode('latin-1').decode('utf-8')
    except (UnicodeEncodeError, UnicodeDecodeError):
        return s


def cfloat(v):
    f = struct.unpack('f', struct.pack('f', float(v)))[0]
    h = f.hex()
    return h + 'f'


def cstr_bytes(s):
    out = []
    for b in s.encode('utf-8'):
        if b == 0x22 or b == 0x5c:
            out.append('\\%c' % b)
        elif 32 <= b < 127:
            out.append(chr(b))
        else:
            out.append('\\%03o' % b)
    return ''.join(out)


def main():
    cats = json.load(open(sys.argv[1], encoding='utf-8'))['pages']['13']['categories']
    path = sys.argv[2]
    src = open(path, encoding='utf-8').read()

    blob = b''
    rows = []
    for c in cats:
        if c['first'] != len(rows):
            raise SystemExit('category %s starts at %d, expected %d' % (c['name'], c['first'], len(rows)))
        for r in c['rows']:
            name = fix(r['name'])
            suffix = fix(r['suffix']) if r.get('suffix') else ''
            text_offset = len(blob)
            blob += (name + (' ' + suffix if suffix else '')).encode('utf-8') + b'\0'
            z = r['z'] if r.get('z') is not None else -100000.0
            h = r.get('heading_rad')
            h = NONE_HEADING if (h is None or abs(h) >= 1e8) else h
            rows.append(dict(x=r['x'], y=r['y'], z=z, h=h, text_offset=text_offset,
                             label=r.get('label_hash') or '0x0', label2=r.get('label2_hash') or '0x0', suffix=suffix))
    for row in rows:                                  # suffix strings follow the fallback names
        row['unknown'] = len(blob) if row['suffix'] else 0
        if row['suffix']:
            blob += row['suffix'].encode('utf-8') + b'\0'
    cat_rows = []
    for c in cats:
        cat_rows.append(dict(text_offset=len(blob), first=c['first'], count=c['count'],
                             label=c.get('title_label_hash') or '0x0'))
        blob += fix(c['name']).encode('utf-8') + b'\0'

    def lines_per_bytes(data, per=90):
        parts, cur = [], b''
        for ch in data:
            cur += bytes([ch])
            if len(cur) >= per and ch >= 32 and ch < 127 and ch != 0x5c:
                parts.append(cur); cur = b''
        if cur:
            parts.append(cur)
        return '\n'.join('    "%s"' % cstr_bytes(p.decode('utf-8')) for p in parts)

    u = lambda v: '0x%08xu' % int(v, 16) if isinstance(v, str) else '0x%08xu' % v
    text = ('const char kPlaceText[%d] __attribute__((section(".table.kPlaceText"), used)) =\n%s;\n\n'
            % (len(blob), lines_per_bytes(blob)))
    places = 'const PlaceRow kPlaces[%d] __attribute__((section(".table.kPlaces"), used)) = {\n' % len(rows)
    places += ''.join('    {%s, %s, %s, %s, %s, %s, %s, %s},\n' % (
        cfloat(r['x']), cfloat(r['y']), cfloat(r['z']), cfloat(r['h']), u(r['text_offset']), u(r['label']), u(r['label2']), u(r['unknown']))
        for r in rows)
    places += '};\n\n'
    placecats = 'const CategoryRow kPlaceCats[%d] __attribute__((section(".table.kPlaceCats"), used)) = {\n' % len(cat_rows)
    placecats += ''.join('    {%s, 0x%04xu, 0x%04xu, %s},\n' % (u(c['text_offset']), c['first'], c['count'], u(c['label'])) for c in cat_rows)
    placecats += '};\n'

    def replace(src, header_re, new):
        """Replaces the table whose header matches header_re up to the first line that is exactly '};'."""
        lines = src.split('\n')
        for i, line in enumerate(lines):
            if re.match(header_re, line):
                j = next(k for k in range(i + 1, len(lines)) if lines[k] == '};')
                return '\n'.join(lines[:i] + new.rstrip('\n').split('\n') + lines[j + 1:])
        raise SystemExit('table not found: ' + header_re)
    src = replace(src, r'const PlaceRow kPlaces\[\d+\][^=]*= \{', places)
    src = replace(src, r'const CategoryRow kPlaceCats\[\d+\][^=]*= \{', placecats)
    lines = src.split('\n')
    i = next(k for k, line in enumerate(lines) if re.match(r'const char kPlaceText\[\d+\][^=]*=', line))
    j = next(k for k in range(i, len(lines)) if lines[k].endswith('";'))
    src = '\n'.join(lines[:i] + text.rstrip('\n').split('\n') + lines[j + 1:])
    open(path, 'w', encoding='utf-8').write(src)
    print('places refreshed: %d categories, %d rows, blob %d bytes' % (len(cat_rows), len(rows), len(blob)))


if __name__ == '__main__':
    main()
