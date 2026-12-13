import json
import re
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DebugMenuTest(unittest.TestCase):
    def test_rows_and_navigation(self):
        rows = json.loads((ROOT / 'tests/debug_v06.json').read_text())
        self.assertEqual(len(rows), 44)
        wanted = [r for r in rows if r['status'] in {'deels: ontbreekt', 'afwezig'}]
        self.assertEqual(len(wanted), 6)
        # The open debug root retains its extra Fonts header and three rows.
        targets = {1: (1, iter((0, 1, 2, 7, 8, 9, 10))), 4: (4, iter(range(14))),
                   5: (5, iter(range(2))), 6: (6, iter(range(3))),
                   21: (21, iter(range(15))), 169: (177, iter(range(3)))}
        with tempfile.TemporaryDirectory() as d:
            h = Path(d) / 'debug_expected.h'
            records = []
            for r in rows:
                page, indices = targets[r['page']]
                row = next(indices)
                records.append(f'{{{page}, {row}, {r["type"]}, {r["action"]}, {r["arg"]}, {json.dumps(r["label"])}}},')
            h.write_text('\n'.join(records))
            shared = (ROOT / 'src/tables/menu_pages.c').read_text()
            names = ('kDebug', 'kPreview', 'kNested', 'kTextures', 'kNotify')
            tables = Path(d) / 'legacy_debug.c'
            fragments = []
            for name in names:
                match = re.search(rf'const MenuItem {name}\[\d+\].*?\n\}};', shared, re.S)
                assert match is not None, name
                fragments.append(match[0])
            tables.write_text('#include "debug_menu.h"\nextern int32_t g_font[3], g_soundCount, g_pv[7], '
                              'g_blipCount, g_imgDictCount, g_animCount;\nextern const char* const kQuality[4];\n'
                              + '\n'.join(fragments))
            exe = Path(d) / 'debug_host'
            subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Isrc', '-I'+d,
                            '-D__attribute__(x)=', 'tests/debug_host.c', 'tests/fx_host_stub.c', str(tables),
                            'src/debug_menu.c', 'src/tables/menu_debug.c', '-o', str(exe)], cwd=ROOT, check=True)
            subprocess.run([str(exe)], check=True)

    def test_existing_notification_consumer(self):
        src = ROOT / 'src'
        self.assertIn('case 18: g_nfReq = item->arg; return;', (src / 'pad.c').read_text())
        hooks = (src / 'hooks.c').read_text()
        self.assertIn('notification_request();', hooks)
        offsets = (src / 'offsets.h').read_text()
        for name, addr in {'HELP_TEXT': 0x5712040, 'TIMED_HELP': 0x5712480,
                           'TICKER_TEXT': 0x5712b80, 'TOAST': 0x5712bc0}.items():
            value = re.search(rf'#define GAME_{name} UINT64_C\((0x[0-9a-f]+)\)', offsets)
            assert value is not None, name
            self.assertEqual(int(value[1], 16), addr)
        with tempfile.TemporaryDirectory() as d:
            match = re.search(r'static void notification_request\(void\)\n\{.*?\n\}', hooks, re.S)
            assert match is not None
            (Path(d) / 'debug_notification_consumer.h').write_text(match[0])
            exe = Path(d) / 'notify_host'
            subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I'+d,
                            'tests/debug_notifications_host.c', '-o', str(exe)], cwd=ROOT, check=True)
            subprocess.run([str(exe)], check=True)
