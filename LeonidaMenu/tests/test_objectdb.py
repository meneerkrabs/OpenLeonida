import importlib.util
import os
import re
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location('gen_objectdb', ROOT / 'tools/gen_objectdb.py')
assert SPEC is not None and SPEC.loader is not None
GEN = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GEN)
LOADER = Path(os.environ.get('OBJECTDB_LOADER', '~/Downloads/LeonidaMenu_v0.6/LeonidaLoader_v0.6.elf')).expanduser()
CATALOG = Path(os.environ.get('OBJECTDB_CATALOG', '~/.local/share/gta6-ship/out/nest/levels_concat/named.tsv')).expanduser()
OUT = ROOT / 'LeonidaMenu/src/tables/menu_objectdb.c'


class ObjectDBTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (LOADER.is_file() and CATALOG.is_file()):
            raise unittest.SkipTest('Set OBJECTDB_LOADER and OBJECTDB_CATALOG for source verification')
        cls.blob = LOADER.read_bytes()[0xd27e70:0xdc5e50]
        cls.cats, cls.raw = GEN.decode(cls.blob)
        cls.catalog = GEN.game_catalog(CATALOG, {row[0] for row in cls.raw})
        cls.kept, cls.removed = GEN.filter_rows(cls.raw, cls.catalog)

    def test_counts_and_coverage(self):
        self.assertEqual(len(self.cats), 103)
        self.assertEqual(len(self.raw), 13412)
        self.assertEqual(len(self.kept), 13407)
        self.assertEqual(len(self.removed), 5)
        for i, (_, first, count) in enumerate(GEN.category_ranges(self.cats, self.kept)):
            self.assertTrue(count > 0)
            self.assertTrue(all(row[2] == i for row in self.kept[first:first+count]))
        self.assertEqual(sum(c[2] for c in GEN.category_ranges(self.cats, self.kept)), len(self.kept))

    def test_emitted_hashes_are_unique_and_in_both_sources(self):
        text = OUT.read_text()
        matches = re.findall(r'\{UINT64_C\(0x([0-9a-f]{16})\), OBJECT_NAME_OFFSET\(([0-9]+), ([0-9]+)\)\}', text)
        blob_match = re.search(r'const char kObjectBrowserModelNames\[\] =\n((?:    "[^"]*"[;\n])+)', text)
        assert blob_match is not None
        blob_c = ''.join(re.findall(r'"([^"]*)"', blob_match.group(1)))
        names_blob = blob_c.encode('ascii').replace(b'\\0', b'\0')
        bases_match = re.search(r'const uint32_t kObjectBrowserNameBases\[\] = \{([^}]+)\}', text)
        assert bases_match is not None
        bases = [int(n) for n in re.findall(r'\d+', bases_match.group(1))]
        self.assertEqual(bases, [int(matches[i][1]) for i in range(0, len(matches), 256)])
        for i, (_, absolute, relative) in enumerate(matches):
            self.assertEqual(int(absolute), bases[i // 256] + int(relative))
            self.assertLess(int(relative), 1 << 16)
        emitted = [(int(h, 16), names_blob[int(off):].split(b'\0', 1)[0].decode('ascii')) for h, off, _ in matches]
        self.assertEqual(emitted, [(h, n) for h, n, _ in self.kept])
        source = set(struct.iter_unpack('<Q40s', self.blob[3360:]))
        self.assertEqual(len(emitted), len({h for h, _ in emitted}))
        for h, n in emitted:
            self.assertIn((h, n.encode().ljust(40, b'\0')), source)
            self.assertIn(n, self.catalog[h])
        self.assertIn((0x6c0da6b3a572b265, 'prop_am_plywood_stack_01a'), emitted)
        self.assertEqual(OUT.read_text(), GEN.render(self.cats, self.kept))

    def test_wrong_blob_and_corrupted_layout_rejected(self):
        with self.assertRaises(ValueError):
            GEN.decode(self.blob[:-1])
        broken = bytearray(self.blob)
        struct.pack_into('<I', broken, 64, 1)
        with self.assertRaises(ValueError):
            GEN.decode(broken)


class ObjectBrowserTest(unittest.TestCase):
    def test_browser_to_creator_mailbox(self):
        src = ROOT / 'LeonidaMenu/src'
        tests = Path(__file__).resolve().parent
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / 'objectbrowser_test'
            for flags in ([], ['-DOL_PANDAMART']):
                subprocess.run([
                    'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', *flags, '-I', str(src),
                    str(src / 'objectbrowser.c'), str(OUT), str(tests / 'fx_host_stub.c'),
                    str(tests / 'objectbrowser_worker.c'), '-o', str(exe),
                ], check=True)
                subprocess.run([str(exe)], check=True)
