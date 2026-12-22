"""Object Spooner page module: rows in v0.6 order, real state, documented effects."""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLE = SRC / 'tables' / 'menu_spooner.c'
MODULE = SRC / 'spooner_menu.c'
HEADER = SRC / 'spooner_menu.h'


class Spooner(unittest.TestCase):
    def run_host(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'spooner'
            # The generated tables carry ELF section names; the host build drops them.
            subprocess.run([
                'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                '-D__attribute__(x)=', '-I', str(SRC), str(HERE / 'test_spooner_menu.c'),
                str(TABLE), str(MODULE), '-o', str(exe),
            ], check=True, timeout=20)
            result = subprocess.run([exe], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('spooner menu: ok', result.stdout)

    def test_rows_state_and_dispatch(self):
        self.run_host()

    def test_every_action_row_documents_effect_or_missing_proof(self):
        rows = [line for line in TABLE.read_text().splitlines() if '.type = 0' in line]
        local = [line for line in rows if 'SPOONER_TOW_TEST_MARKER' in line]
        self.assertEqual(len(local), 1)
        self.assertIn('Test: attach nearby prop', local[0])
        rows = [line for line in rows if line not in local]
        self.assertEqual(len(rows), 17)  # three former unavailable actions now link to browsers
        missing = [line for line in rows if not re.search(r'/\* effect: (needs |existing .*v0\.6 )', line)]
        self.assertEqual(missing, [], 'action rows without an effect comment')

    def test_no_game_addresses_are_invented(self):
        for path in (TABLE, MODULE, HEADER):
            text = re.sub(r'/\*.*?\*/|//[^\n]*', '', path.read_text(), flags=re.S)
            self.assertIsNone(re.search(r'0x[0-9a-fA-F]+', text), path.name)
            self.assertNotIn('GAME_', text)

    def test_carries_the_v06_action_and_argument(self):
        text = TABLE.read_text()
        # v0.6 action 55 (typed names, delete, stash, animal) and 74 (towing)
        # are replaced by module actions; the arguments survive.
        for arg in (32, 33, 1, 2, 5, 12, 13, 3, 4, 16, 17, 18, 19, 20, 21):
            self.assertRegex(text, r'\.arg = %d,' % arg)

    def test_local_marker_keeps_pad_dispatch(self):
        self.assertRegex((SRC / 'pad.c').read_text(),
                         r'arg == SPOONER_TOW_TEST_MARKER\)\s*\{\s*'
                         r'ship_link_queue_current\(\);\s*return;\s*\}\s*'
                         r'if \(!spooner_trailer_action\(')

    def test_pages_sit_in_the_reserved_generated_range(self):
        header = HEADER.read_text()
        page = {name: int(number) for name, number in
                re.findall(r'#define SPOONER_MENU_PAGE_([A-Z]+) (\d+)', header)}
        self.assertEqual(page['FIRST'], 73)
        self.assertEqual(page['LAST'], 78)
        self.assertEqual(sorted({page['OBJECTS'], page['SPAWN'], page['REMOVE'], page['EXTRAS'],
                                 page['SETTINGS'], page['TOWING']}), list(range(73, 79)))
        registered = re.search(r'const MenuPage kSpoonerPages\[(\d+)\]', TABLE.read_text())
        self.assertEqual(int(registered.group(1)), page['LAST'] - page['FIRST'] + 1)
        # A static kPages entry would be wrong: items.c already claims 73..78 in
        # its generated-row bitmask, so the pages must answer through get_item.
        self.assertNotIn('kSpoonerPages', (SRC / 'tables' / 'menu_pages.c').read_text())


if __name__ == '__main__':
    unittest.main()
