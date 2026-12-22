"""Pin the v0.6 addresses, slots and constants of spooner_more.c and run its host worker.

Source of truth: leonida06-menu.elf (see docs/v06-portproces.md). Natives are quoted with the 0x400000 image bias that
tools/v06_port.py --verify applies; plain functions are absolute and not shifted.
"""
from pathlib import Path
import hashlib
import os
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HDR = (ROOT / 'src' / 'spooner_more.h').read_text()
BIAS = 0x400000


def define(name):
    m = re.search(r'#define\s+' + name + r'\s+(?:UINT64_C\()?([-(]*[0-9a-fA-Fx.u]+f?)\)?', HDR)
    assert m, name
    return m.group(1)


def num(name):
    return int(define(name).rstrip('u').lstrip('('), 0)


class SpoonerMore(unittest.TestCase):
    def test_natives_and_slots(self):
        # name: (our address, v0.6 dispatcher address = ours - BIAS, slots quoted in the header comment)
        natives = {
            'SPOONER_MORE_NAT_REVEAL': (0x7115a90, 0x6d15a90, 3),
            'SPOONER_MORE_NAT_IS_PED': (0x70d2250, 0x6cd2250, 2),
            'SPOONER_MORE_NAT_REQUEST_MODEL': (0x70d1e10, 0x6cd1e10, 2),
            'SPOONER_MORE_NAT_MODEL_LOADED': (0x70d0cd0, 0x6cd0cd0, 2),
            'SPOONER_MORE_NAT_RELEASE_MODEL': (0x70d6590, 0x6cd6590, 2),
            'SPOONER_MORE_NAT_PED_POLL': (0x6fadd30, 0x6badd30, 2),
        }
        for name, (ours, elf, slots) in natives.items():
            self.assertEqual(num(name), ours, name)
            self.assertEqual(ours - BIAS, elf, name)
            line = re.search(r'#define\s+' + name + r'.*', HDR).group(0)
            self.assertIn('%d slots' % slots, line, name)

    def test_plain_functions_not_shifted(self):
        self.assertEqual(num('SPOONER_MORE_FN_PED_PREPARE'), 0x2ec0430)
        self.assertEqual(num('SPOONER_MORE_FN_PED_CREATE'), 0x1d07e80)
        self.assertEqual(num('SPOONER_MORE_FN_BAG_NAME'), 0x4c15a)

    def test_menu_globals_and_args(self):
        for name, v in {
            'SPOONER_MORE_G_CASH': 0x11902c, 'SPOONER_MORE_G_ANIMAL': 0x147b30,
            'SPOONER_MORE_G_REVEAL_COUNT': 0x147b34, 'SPOONER_MORE_G_REVEAL_ACTIVE': 0x147b38,
            'SPOONER_MORE_G_RNG_SEED': 0x118ff0, 'SPOONER_MORE_RNG_SEED0': 0x9e3779b9,
            'SPOONER_MORE_CASH_DEFAULT': 10000, 'SPOONER_MORE_CASH_MIN': 1000,
            'SPOONER_MORE_CASH_MAX': 1000000, 'SPOONER_MORE_CASH_STEP': 1000,
            'SPOONER_MORE_ARG_DROP_BAG': 3, 'SPOONER_MORE_ARG_SPAWN_ANIMAL': 4, 'SPOONER_MORE_ARG_REVEAL_MAP': 8,
            'SPOONER_MORE_ARG_TYPE_PED': 33, 'SPOONER_MORE_ARG_PED_ROW_BASE': 0x200000,
            'SPOONER_MORE_REVEAL_COLS': 0x42, 'SPOONER_MORE_REVEAL_CELLS': 0x1104, 'SPOONER_MORE_REVEAL_PER_TICK': 0x30,
            'SPOONER_MORE_BAG_MODELS': 3, 'SPOONER_MORE_MODEL_ROWS': 0x680, 'SPOONER_MORE_ANIMAL_GROUPS': 7,
            'SPOONER_MORE_REGISTRY_COUNT': 0xe961804, 'SPOONER_MORE_REGISTRY_SLOT': 0xe961810,
            'SPOONER_MORE_REGISTRY_STRIDE': 0x58, 'SPOONER_MORE_ID_MASK': 0x3fffff,
            'SPOONER_MORE_PED_RETRY_MAX': 0x12d, 'SPOONER_MORE_PED_REREQUEST': 0x1e,
            'SPOONER_MORE_PAGE_SAVED_MAPS': 186, 'SPOONER_MORE_PAGE_SAVED_VEHICLES': 187,
            'SPOONER_MORE_SAVED_ACTION': 0x43, 'SPOONER_MORE_SAVED_OPEN_BASE': 0x100,
            'SPOONER_MORE_SAVED_MAPS_SAVE_ARG': 0x41, 'SPOONER_MORE_SAVED_MAPS_RELOAD_ARG': 0x40,
            'SPOONER_MORE_SAVED_VEH_SAVE_ARG': 0x51, 'SPOONER_MORE_SAVED_VEH_RELOAD_ARG': 0x50,
        }.items():
            self.assertEqual(num(name), v, name)

    def test_float_constants(self):
        self.assertEqual(define('SPOONER_MORE_REVEAL_ORIGIN').lstrip('('), '-6500.0f')   # rodata 0xd3830 = 0xc5cb2000
        self.assertEqual(define('SPOONER_MORE_REVEAL_STEP').lstrip('('), '200.0f')       # rodata 0xd38d4 = 0x43480000
        self.assertEqual(define('SPOONER_MORE_BAG_DISTANCE').lstrip('('), '4.0f')        # rodata 0xd3824
        self.assertEqual(define('SPOONER_MORE_BAG_Z_OFFSET').lstrip('('), '-0.9f')       # rodata 0xd39e4
        self.assertEqual(define('SPOONER_MORE_FORWARD_MIN').lstrip('('), '0.01f')        # rodata 0xd3858

    def test_generated_table_is_pinned(self):
        inc = (ROOT / 'src' / 'spooner_more_table.inc').read_text()
        self.assertIn('77ef46f5ee9aca04fed4034ddf9bd941b3e8d94459c09223fcbececd34aafca2', inc)
        rows = re.findall(r'\{UINT64_C\(0x([0-9a-f]{16})\), 0x([0-9a-f]{8})u\}', inc)
        self.assertEqual(len(rows), 0x680)
        raw = b''.join(int(m, 16).to_bytes(8, 'little') + int(h, 16).to_bytes(4, 'little') for m, h in rows)
        self.assertEqual(hashlib.sha256(raw).hexdigest(), '77ef46f5ee9aca04fed4034ddf9bd941b3e8d94459c09223fcbececd34aafca2')
        groups = re.search(r'k_groups\[[^=]*=\s*\{(.*)\};', inc).group(1)
        self.assertEqual(re.findall(r'\{(\d+), (\d+)\}', groups),
                         [('391', '43'), ('434', '7'), ('441', '68'), ('509', '64'), ('573', '34'), ('607', '12'), ('619', '33')])

    def test_host_worker(self):
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / 'spooner_more'
            subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT / 'src'),
                            'tests/spooner_more_worker.c', 'tests/fx_host_stub.c', 'tests/fx_write_stub.c',
                            'src/spooner_more.c', '-lm', '-o', str(exe)], cwd=ROOT, check=True, timeout=60)
            r = subprocess.run([exe], capture_output=True, text=True, timeout=15)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual(r.stdout.strip().splitlines()[-1], '0 checks failed')


if __name__ == '__main__':
    unittest.main()
