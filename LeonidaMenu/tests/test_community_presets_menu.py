"""Exercise the shared browser and real codecs with delayed FS replies."""
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class PresetBrowser(unittest.TestCase):
    def run_browser(self, scenario):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'presets'
            browser = SRC / 'community_presets_menu.c'
            subprocess.run([
                'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-ffreestanding',
                '-I', str(SRC), str(HERE / 'test_community_presets_menu.c'),
                str(browser), str(SRC / 'community_garage.c'),
                str(SRC / 'community_outfit.c'), '-o', str(exe),
            ], check=True, timeout=20)
            result = subprocess.run([exe, scenario], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_spooner_folders_list_only(self):
        self.run_browser('spooner')

    def test_outfit_lists_reloads_and_reads_only_metadata(self):
        self.run_browser('outfit')

    def test_outfit_wires_into_menu_dispatch(self):
        self.assertIn('.page = COMMUNITY_OUTFIT_MENU_PAGE, .label = "Saved outfits (XML)"',
                      (SRC / 'items.c').read_text())
        self.assertIn('return community_presets_menu_item(page, index, item, label);',
                      (SRC / 'items.c').read_text())
        pad = (SRC / 'pad.c').read_text()
        self.assertIn('return community_presets_menu_count(page);', pad)
        self.assertIn('community_presets_menu_action(item->action, item->arg);', pad)
        self.assertIn('case COMMUNITY_OUTFIT_MENU_PAGE: return COMMUNITY_OUTFIT_MENU_TITLE;',
                      (SRC / 'gfx_tick.c').read_text())
        self.assertIn('community_presets_menu_tick();', (SRC / 'teleport.c').read_text())

    def test_garage_reads_normal_presets_and_keeps_separate_folder_state(self):
        self.run_browser('garage')

    def test_bounds_and_malformed_replies_do_not_publish_details(self):
        self.run_browser('bounds')

    def test_garage_wires_into_vehicle_menu(self):
        tables = (SRC / 'tables' / 'menu_pages.c').read_text()
        vehicle = tables.split('const MenuItem kVehicle[')[1].split('};')[0]
        self.assertIn('{1, COMMUNITY_GARAGE_MENU_PAGE, 0, 0, 0, "Garage (saved cars)"', vehicle)
        self.assertIn('case COMMUNITY_GARAGE_MENU_PAGE: return COMMUNITY_GARAGE_MENU_TITLE;',
                      (SRC / 'gfx_tick.c').read_text())
