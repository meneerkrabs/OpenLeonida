"""Every page registered in kPages must declare the full length of its row table, or trailing rows are unreachable."""
import pathlib, re, unittest
src = pathlib.Path(__file__).resolve().parents[1] / 'src' / 'tables'
class PageCounts(unittest.TestCase):
    def test_registered_counts_match_table_sizes(self):
        text = (src / 'menu_pages.c').read_text() + ''.join(p.read_text() for p in src.glob('menu_*.c'))
        sizes = {m.group(1): int(m.group(2)) for m in re.finditer(r'const MenuItem (\w+)\[(\d+)\]', text)}
        registered = {m.group(1): int(m.group(2)) for m in re.finditer(r'\{\s*(k\w+),\s*(\d+)u\s*\}', text)}
        self.assertTrue(sizes and registered)
        wrong = {name: (registered[name], sizes[name]) for name in registered if name in sizes and registered[name] != sizes[name]}
        self.assertEqual(wrong, {}, f'page count differs from table size (registered, actual): {wrong}')
        for name in ('kMain', 'kTeleport', 'kTpMove', 'kSettings'):
            self.assertIn(name, registered)
            self.assertEqual(registered[name], sizes[name])
if __name__ == '__main__':
    unittest.main()
