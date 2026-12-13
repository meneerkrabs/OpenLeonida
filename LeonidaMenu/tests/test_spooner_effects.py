"""Object Spooner effects: roster of spawned entities, delete rows, freeze toggle (host, fx stub)."""
import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'spooner_effects.c'
HEADER = SRC / 'spooner_effects.h'
TSV = ROOT / 'tools' / 'game' / 'native_handlers.tsv'


class SpoonerEffects(unittest.TestCase):
    def test_roster_delete_and_freeze_on_the_host(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            flags = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC), '-c']
            # The stub's recorder is renamed so the test can answer GET_ENTITY_TYPE per entity
            # in front of it; the stub source itself is untouched.
            subprocess.run(flags + ['-Dfx_native=fx_host_native_inner', str(HERE / 'fx_host_stub.c'),
                                    '-o', str(tmp / 'stub.o')], check=True, timeout=30)
            # The row tables carry ELF section names; the host build drops them.
            for name, path in (('table', SRC / 'tables' / 'menu_spooner.c'), ('menu', SRC / 'spooner_menu.c')):
                subprocess.run(flags + ['-D__attribute__(x)=', str(path), '-o', str(tmp / (name + '.o'))],
                               check=True, timeout=30)
            subprocess.run(flags + [str(MODULE), '-o', str(tmp / 'effects.o')], check=True, timeout=30)
            subprocess.run(flags + [str(HERE / 'test_spooner_effects.c'), '-o', str(tmp / 'test.o')],
                           check=True, timeout=30)
            exe = tmp / 'spooner_effects'
            subprocess.run(['cc', str(tmp / 'test.o'), str(tmp / 'effects.o'), str(tmp / 'stub.o'),
                            str(tmp / 'table.o'), str(tmp / 'menu.o'), '-o', str(exe)], check=True, timeout=30)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('spooner effects: ok', result.stdout)

    def test_handler_provenance(self):
        rows = {}
        for line in TSV.read_text().splitlines():
            cell = line.split('\t')
            if len(cell) >= 5 and not line.startswith('#'):
                rows[cell[2]] = (int(cell[0], 16), cell[3])
        text = MODULE.read_text()
        used = dict(re.findall(r'#define\s+SPN_(\w+)\s+(0x[0-9a-fA-F]+)u?\b', text))
        self.assertEqual(used, {
            'DELETE_ENTITY': '0x6f6ca10', 'GET_ENTITY_TYPE': '0x6f5ba70',
            'OBJECT_FREEZE': '0x6f641e0', 'RESOLVE': '0xaccc70',
            'REMOVE_OBJECT': '0x20748c0', 'LOCAL_PED': '0xe0dbcb0',
        })
        for name, params in [('DELETE_ENTITY', 'Entity p0'), ('GET_ENTITY_TYPE', 'Entity p0')]:
            self.assertEqual(rows[name], (int(used[name], 16), params))
        self.assertEqual(rows['_0x294E68AB82610485'][0], int(used['OBJECT_FREEZE'], 16))
        shapes = json.loads((ROOT / 'parity/v06/actions/shapes.json').read_text())
        self.assertEqual((shapes['0x6b641e0']['shape'], shapes['0x6b641e0']['args']), ('native', 3))
        self.assertEqual((shapes['0x20748c0']['shape'], shapes['0x20748c0']['args']), ('function', 1))
        # Every address literal in the module is accounted for, including plain functions and data.
        literals = set(re.findall(r'0x[0-9a-fA-F]{5,}', re.sub(r'/\*.*?\*/', '', text, flags=re.S)))
        self.assertEqual(literals, set(used.values()))


    def test_the_game_is_reached_only_through_fx(self):
        for path in (MODULE, HEADER):
            text = path.read_text()
            for banned in ('natives.h', 'offsets.h', 'runtime.h', 'nat_result', 'GAME_', 'string.h',
                           'memcpy', 'memset', 'memcmp', 'strlen'):
                self.assertNotIn(banned, text, '%s in %s' % (banned, path.name))


if __name__ == '__main__':
    unittest.main()
