"""Run the read-only menu adapter and actual Favorites flow with a delayed file client."""
import pathlib
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class FavoritesMenu(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.exe = pathlib.Path(tmp.name) / 'favorites-menu'
        subprocess.run([
            'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-ffreestanding',
            '-I', str(SRC), str(HERE / 'test_community_favorites_menu.c'),
            *(str(SRC / (name + '.c')) for name in (
                'community_favorites_menu', 'community_favorites_flow', 'community_favorites')),
            '-o', str(cls.exe),
        ], check=True, timeout=20)

    def scenario(self, name):
        result = subprocess.run([self.exe, name], capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_view_lists_once_then_reload_refreshes(self):
        self.scenario('browse')

    def test_select_reads_xml_and_exposes_only_read_only_details(self):
        self.scenario('read')

    def test_player_page_wires_read_only_actions_and_tick(self):
        # The console hooks are not executed on host. Check the actual call sites.
        tables = (SRC / 'tables' / 'menu_pages.c').read_text()
        pad = (SRC / 'pad.c').read_text()
        items = (SRC / 'items.c').read_text()
        gfx = (SRC / 'gfx_tick.c').read_text()
        tick = (SRC / 'teleport.c').read_text()
        header = (SRC / 'community_favorites_menu.h').read_text()
        page = header.split('#define COMMUNITY_FAVORITES_MENU_PAGE ')[1].splitlines()[0]
        player = tables.split('const MenuItem kPlayer[')[1].split('};')[0]
        self.assertIn(f'{{1, {page}, 0, 0, 0, "Model favorites (XML)",', player)
        self.assertRegex(tables, r'\{ kPlayer, 5u \}')
        self.assertIn('case COMMUNITY_FAVORITES_MENU_PAGE: return community_favorites_menu_count();', pad)
        self.assertRegex(pad, r'case COMMUNITY_FAVORITES_MENU_RELOAD:\s+case COMMUNITY_FAVORITES_MENU_READ:\s+'
                              r'community_favorites_menu_action\(item->action, item->arg\);\s+return;')
        self.assertIn('return community_favorites_menu_item(index, item, label);', items)
        self.assertIn('case COMMUNITY_FAVORITES_MENU_PAGE: return COMMUNITY_FAVORITES_MENU_TITLE;', gfx)
        self.assertRegex(tick, r'ol_menu_tick_completed\(\);\s+community_favorites_menu_tick\(\);')
