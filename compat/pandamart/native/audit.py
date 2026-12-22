"""Print the v7 native crosswalk. Read Rust as text; never invoke a handler."""
import argparse
import csv
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[3]
TABLE = ROOT / 'tools/romp/sdk-native-table/data/native_table.tsv'
GLUE = ROOT / 'tools/romp/vise-luau/menu-link/src-vise/vise_glue.c'
FOCUS = ('shop', 'shopconfig', 'shopdealer', 'shopdealerstock', 'shopdealerluxury',
         'shopdealertruck', 'business', 'modsave')
NATIVE = re.compile(r'^\s*native\("([^"]+)",\s*(0x[\da-fA-F_]+),\s*"(\w+)",\s*(0x[\da-fA-F_]+)\)', re.M)


def audit(source):
    src = source / 'apps/larp/src'
    groups = (src / 'modaddr.rs').read_text(encoding='utf-8')
    block = re.search(r'const CORE: .*? = \[(.*?)\];', groups, re.S)
    core = set(re.findall(r'"(\w+)"', block[1])) if block else set()
    text = (source / 'crates/modsig/src/table.rs').read_text(encoding='utf-8')
    rows = NATIVE.findall(text)
    ids = {int(h, 16) for _, _, _, h in rows}
    if len(core) != 11 or len(rows) != 439 or len(ids) != 439 or len(re.findall(r'^\s*native\(', text, re.M)) != 439:
        raise SystemExit('Expected PandaMart v7 (e1732d8): 11 CORE groups and 439 distinct native IDs')

    # The legacy key identifies a declaration inside v7 only. Never emit it as a handler.
    sites = {}
    for module in FOCUS:
        path = src / (module + '.rs')
        for line, code in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
            for key in re.findall(r'\bAddr\((0x[\da-fA-F_]+)\)', code.split('//', 1)[0]):
                sites.setdefault(int(key, 16), []).append(f'{path.name}:{line}')

    with TABLE.open(encoding='utf-8') as stream:
        table = {int(r['joaat-hash'], 16): r for r in csv.DictReader(stream, delimiter='\t')}
    glue = re.search(r'\bkEntries\[\]\s*=\s*\{(.*?)\};', GLUE.read_text(encoding='utf-8'), re.S)
    linked = {int(h, 16): int(a, 16) for h, a in re.findall(
        r'\{(0x[\da-fA-F]+)ull,\s*(0x[\da-fA-F]+)ull\}', glue[1])} if glue else {}
    if not linked or any(int(table[h]['ps5_handler'] or '0', 16) != a or not a for h, a in linked.items()):
        raise SystemExit('Check kEntries format and handler mappings')

    out = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
    out.writerow(('hash', 'v7_name', 'group', 'core', 'focus_sites', 'ps5_handler', 'table_name', 'verification', 'linked'))
    for name, key, group, number in rows:
        h = int(number, 16)
        row = table[h]
        out.writerow((f'0x{h:016X}', name, group, 'yes' if group in core else 'no',
                      ','.join(sites.get(int(key, 16), ())), row['ps5_handler'], row['naam'],
                      row['verificatie'], 'yes' if h in linked else 'no'))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='unpacked PandaMart v7 source root')
    audit(parser.parse_args().source)
