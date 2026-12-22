"""Compile the root cases with the generated main table and real submenu providers."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

SRC = Path(__file__).resolve().parents[1] / 'src'
PROVIDERS = ('weapon', 'bodyguard', 'self', 'particles', 'gamemods', 'xml_slots', 'ipl', 'stats', 'wanted', 'spooner')


class RootLinks(unittest.TestCase):
    def test_links(self):
        pages = (SRC / 'tables/menu_pages.c').read_text()
        items = (SRC / 'items.c').read_text()
        pad = (SRC / 'pad.c').read_text()
        mcp = (SRC / 'mcp_menu.c').read_text()
        valid = mcp[mcp.index('static int mm_page_ok('):mcp.index('/* Appends a decimal')]
        main = pages[pages.index('const MenuItem kMain['):pages.index('const MenuItem kDebug[')]
        entries = re.findall(r'\{ (\w+), (\d+)u \}', pages.split('const MenuPage kPages[')[1])
        # This probe compiles the non-MDSL switch, not the extra virtual-page link.
        pad = re.sub(r'^#ifdef OL_MDSL$.*?^#endif$', '', pad, flags=re.M | re.S)
        count = next(line for line in pad.splitlines() if 'return (int32_t)kPages[0].count' in line)
        switch = items[items.index('if (page == 0 && index >='):items.index('if ((page == COMMUNITY_GARAGE')]
        code = '#include <stdio.h>\n#include "tables.h"\n#include "consumables_menu.h"\n'
        code += ''.join(f'#include "{name}_menu.h"\n' for name in PROVIDERS)
        code += '#include "debug_menu.h"\n#include "objectbrowser.h"\n#include "spooner_browser.h"\n#include "community_presets_menu.h"\n'
        code += valid
        code += main + 'const MenuPage kPages[84] = {{kMain, ' + entries[0][1] + '}};\n'
        code += 'static int root_count(int page) {\n' + count + '\nreturn 0; }\n'
        code += 'static int root_item(int page, int index, MenuItem *item) {\n' + switch
        code += '*item = kMain[index]; return 1; }\n'
        code += '''
int main(void) {
    MenuItem link, first;
    char label[512];
    int n = root_count(0);
    printf("%d\\n", n);
    for (int i = 0; i < n; ++i) {
        if (!root_item(0, i, &link) || link.type != 1 || !mm_page_ok(link.page)) return 1;
        printf("%d %s\\n", link.page, link.label);
    }
    if (root_item(0, n, &link)) return 2;
'''
        for i, name in enumerate(PROVIDERS, 10):
            code += f'''    if (!root_item(0, {i}, &link) || {name}_menu_count(link.page) <= 0 ||
        !{name}_menu_item(link.page, 0, &first, label) || !first.label) return {i};
'''
        code += '    return 0;\n}\n'
        sources = [p for name in PROVIDERS for p in (SRC / f'{name}_menu.c', SRC / f'tables/menu_{name}.c')]
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'root'
            strip = '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'
            subprocess.run(['cc', '-std=c17', '-D__attribute__(x)=', '-I', SRC, '-ffunction-sections',
                            '-fdata-sections', strip, '-x', 'c', '-', Path(__file__).with_name('root_status_stub.c'), *sources, '-o', exe],
                           input=code, text=True, check=True)
            result = subprocess.run([exe], capture_output=True, text=True)
        self.assertEqual(result.stdout.splitlines(), [
            '20', '1 Debug Menu', '11 Teleport Menu', '19 Player Model Menu', '37 Vehicle Menu',
            '29 World Menu', '33 Misc Menu', '46 Settings Menu', '53 Animations Menu', '60 Fun Menu',
            '79 Consumables Menu', '90 Weapon Menu', '66 Bodyguard Menu', '84 Self Menu',
            '115 Particles Menu', '117 Game Mods Menu', '185 XML Community Menu', '113 IPL Menu',
            '97 Stats Menu', '96 Wanted Level Menu', '73 Object Spooner Menu'])
        self.assertEqual(result.returncode, 0)
        for link in result.stdout.splitlines()[1:11]:
            table, count = entries[int(link.split()[0])]
            self.assertNotEqual(table, '0')
            self.assertGreater(int(count), 0)
