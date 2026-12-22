"""Cross-check both inventories against actual MenuItem rows, never comment positions."""
import ast
from collections import Counter
import csv
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
TABLES = ROOT / 'LeonidaMenu/src/tables'
DOCS = ROOT / 'docs'


def items(source, table):
    source = re.sub(r'/\*.*?\*/|//[^\n]*', '', source, flags=re.S)
    body = re.search(r'const MenuItem ' + table + r'\[.*?\] [^{]*\{(.*?)\n\};', source, re.S)[1]
    for row in re.findall(r'\{([^{}]*)\}', body):
        label = ast.literal_eval(re.search(r'"(?:\\.|[^"\\])*"', row)[0])
        if row.lstrip().startswith('.'):
            fields = dict(re.findall(r'\.(\w+)\s*=\s*([^,]+)', row))
            yield label, fields.get('action', '0'), fields.get('arg', '0')
        else:
            fields = [x.strip() for x in row.split(',', 5)]
            yield label, fields[2], fields[4]


class Worklist(unittest.TestCase):
    def test_only_initializers_count(self):
        fixture = """/* effect: needs ... {0, 0, 0, 0, 0, "fake"} */
static const MenuItem kExample[] = {
    /* effect: needs a consumer */
    {.action = 55, .arg = 6, .label = "First"},
    {0, 0, 41, 0, 5, "Second"}, /* effect: needs ... */
};
"""
        self.assertEqual(list(items(fixture, 'kExample')), [('First', '55', '6'), ('Second', '41', '5')])

    def test_batches(self):
        data = json.loads((DOCS / 'v06-status.json').read_text())
        for row in data['rows']:
            # A leading batch 13+15 records two passes. Keep the last documented pass.
            note = re.match(r'batch (\d+(?:\+\d+)*)', row['note'])
            if note:
                self.assertEqual(row['batch'], int(note[1].split('+')[-1]))
        self.assertEqual(data['next_batch'], 1 + max(r['batch'] for r in data['rows']))

    def test_inventory(self):
        with (DOCS / 'v06-worklist.csv').open() as f:
            work = list(csv.DictReader(f))
        status = json.loads((DOCS / 'v06-status.json').read_text())['rows']
        self.assertEqual(Counter(r['state'] for r in status), {'blocked': 125, 'ported': 68})
        tables = {}
        # The private 193-row snapshot predates the three public browser links.
        links = {('kSpoonerRoot', 'Saved maps (XML)'): '186',
                 ('kSpoonerRoot', 'Saved vehicles (XML)'): '187',
                 ('kSpoonerSpawn', 'Peds & animals'): '74'}
        for r in work:
            key = r['file'], r['table']
            if key not in tables:
                tables[key] = list(items((TABLES / r['file']).read_text(), r['table']))
            self.assertTrue(r['page'])
            target = links.get((r['table'], r['row']))
            if target:
                self.assertEqual((r['action'], r['arg']), ('SPOONER_MENU_ACTION_UNAVAILABLE', target))
            expected = ('0', '0') if target else (r['action'], r['arg'])
            self.assertEqual(tables[key][int(r['row_index'])], (r['row'], *expected))
        def identity(r):
            return (r['file'], r['table'], int(r['row_index']), r['action'], r['arg'])
        self.assertEqual(len(work), 193)
        self.assertEqual(len(set(map(identity, work))), len(work))
        for rows in work, status:
            self.assertIn(('menu_teleport_rest.c', 'kTeleportRestVehicles', 5, '55', '6'), set(map(identity, rows)))
        def records(rows):
            return Counter((identity(r), r['page'], r['row'], r['addrs']) for r in rows)
        self.assertEqual(records(work), records(status))
