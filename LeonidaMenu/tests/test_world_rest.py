"""Compile the World port and check the C tables against the full v0.6 JSON."""
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
CC = shlex.split(os.environ.get('CC', 'cc'))
PAGES = {86: 149, 87: 150, 149: 151, 218: 152}


def expected_rows():
    groups = {}
    for r in json.loads((HERE / 'fixtures/world-rest.json').read_text()):
        page = r['page']
        # Only missing functional rows are in scope. Do not duplicate existing headers.
        if r['status'] == 'kop' and page in (29, 218):
            continue
        groups.setdefault(PAGES.get(page, page), []).append(r)
    return groups


class TestWorldRest(unittest.TestCase):
    def test_world_rows_and_effects(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            shared = (SRC / 'tables/menu_pages.c').read_text()
            if 'WORLD_REST_ROOT_ROWS' not in shared:
                # Exercise the exact integration without changing any shared file.
                start = shared.index('const MenuItem kWorld[3]')
                end = shared.index('\n};', start)
                shared = shared[:start] + shared[start:end].replace('kWorld[3]', 'kWorld[12]', 1) + '\n    WORLD_REST_ROOT_ROWS' + shared[end:]
                shared = shared.replace('{ kWorld, 3u }', '{ kWorld, 12u }')
            (tmp / 'tables.h').write_text((SRC / 'tables.h').read_text().replace('kWorld[3]', 'kWorld[12]'))
            # Keep the actual shared World definitions and kPages counts, without pulling
            # in unrelated area modules that may be integrated independently.
            used = ['#include "world_rest_menu.h"', '#include "tables.h"', '#include "globals.h"']
            for name in ('kWxWind', 'kWxClouds', 'kWaterLook', 'kWorld', 'kWeatherPage', 'kTime', 'kWater'):
                match = re.search(rf'^const [^\n]*\b{name}\[.*?^\}};', shared, re.M | re.S)
                assert match, name
                used.append(match[0])
            used.append('const MenuPage kPages[] = {')
            for page, name in ((29, 'kWorld'), (30, 'kWeatherPage'), (32, 'kTime'), (36, 'kWater')):
                match = re.search(rf'^\s*(\{{\s*{name}\s*,[^\n]+)', shared, re.M)
                assert match, name
                used.append(f'[{page}] = {match[1]}')
            (tmp / 'menu_pages.c').write_text('\n'.join(used + ['};']))
            fixture = []
            for page, rows in expected_rows().items():
                # v0.7.1 adds two World Menu links after the v0.6 rows (annotations.json, from CONFIG.md).
                extra = [(1, 0, 0, 'Chaos & Zombies'), (1, 0, 0, 'Sky & Physics')] if page == 29 else []
                fixture.append(f'check_count({page}, {len(rows) + len(extra)});')
                for index, (kind, action, arg, label) in enumerate([(r['type'], r['action'], r['arg'], r['label']) for r in rows] + extra):
                    fixture.append(f'check_row({page}, {index}, {kind}, {action}, {arg}, {json.dumps(label)});')
            (tmp / 'world_expected.inc').write_text('\n'.join(fixture))
            exe = tmp / 'world'
            subprocess.run(CC + ['-std=gnu17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                                 '-I' + str(tmp), '-I' + str(SRC),
                                 str(HERE / 'world_rest_host.c'), str(HERE / 'fx_host_stub.c'),
                                 str(tmp / 'menu_pages.c'), str(SRC / 'globals.c'),
                                 str(SRC / 'world_rest_menu.c'), str(SRC / 'world_rest_effects.c'),
                                 str(SRC / 'tables/menu_world_rest.c'), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
