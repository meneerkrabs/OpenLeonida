"""Compile the actual row/effect modules, then compare their dump with the p37 records."""
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
SCRATCH = Path.home() / '.hermes/cache/scratch'
REUSED = ('Spawn Vehicle', 'Paint', 'Customize', 'Wash', 'God mode', 'Bulletproof tyres', 'Dirt (%)')
TARGET = {90: 132, 45: 124, 110: 133, 81: 131, 177: 134}


class Vehx(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.exe = Path(temp.name) / 'vehx'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
                        str(HERE / 'test_vehx_host.c'), str(HERE / 'fx_host_stub.c'),
                        *(str(SRC / f) for f in ('vehx_menu.c', 'vehx_effects.c', 'tables/menu_vehx.c')),
                        '-o', str(cls.exe)], check=True)

    def test_p37_order_and_elf_metadata(self):
        reference = SCRATCH / 'v06-areas/vehicle.json'
        elf_file = SCRATCH / 'rea-parity/leonida06-menu.elf'
        raw = json.loads((ROOT / 'parity/v06/row-metadata.json').read_text())['pages']['37']
        if elf_file.is_file():
            spec = importlib.util.spec_from_file_location('v06_row_metadata', ROOT / 'tools/v06_row_metadata.py')
            assert spec is not None and spec.loader is not None
            elf = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(elf)
            raw = elf.read_pages(elf.Image(elf_file.read_bytes()))[37]
        if reference.is_file():
            rows = [r for r in json.loads(reference.read_text()) if r['page'] == 37]
        else:
            # Clean checkouts have the committed ELF extraction, not the scratch dump.
            rows = [dict(type=r['kind'], action=r['action'], arg=r['arg'], label=r['label']) for r in raw]
        self.assertEqual(len(rows), len(raw))
        actual = subprocess.check_output([self.exe, 'rows'], text=True).splitlines()
        expected = []
        reused = []
        for row, meta in zip(rows, raw):
            sig = [row['type'], row['action'], row['arg'], row['label']]
            self.assertEqual(sig, [meta['kind'], meta['action'], meta['arg'], meta['label']])
            if row['label'] in REUSED:
                reused.append(row['label'])
                continue
            parts = [*sig, TARGET.get(meta['target_page'], 0), meta['flags'], meta['min'], meta['max'], meta['step'],
                     meta.get('value_initial', 0), *(meta['choices'] or [])]
            expected.append('\t'.join(map(str, parts)))
        self.assertCountEqual(reused, REUSED)
        self.assertEqual(len(rows), 67)
        self.assertEqual(actual, expected)

    def test_effects_and_page_guards(self):
        subprocess.run([self.exe], check=True)
