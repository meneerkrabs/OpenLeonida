"""The menu draws no branding: no "Leonida" header, no website line, no footer credit."""

import pathlib
import unittest

SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'


class Branding(unittest.TestCase):
    def test_no_branding_strings_are_drawn(self):
        gfx = (SRC / 'gfx_tick.c').read_text()
        for text in ('Made By AlexZero', 'goodfeelings.cc', '"Leonida"'):
            self.assertNotIn(text, gfx, text)

    def test_branding_hidden_and_hint_fields_follow_navigation(self):
        gfx = (SRC / 'gfx_tick.c').read_text()
        # The old credit bar is now shared by the navigation hint and delete
        # confirmation. Branding must stay hidden even when the hint is shown.
        for field in ('0xd8', '0x1270', '0x108'):
            self.assertIn(f'UI_FIELD({field})->value, "visible", 2, 0);', gfx, field)
        self.assertRegex(gfx, r'rect\(movie, UI_FIELD\(0x48\),[^;]*, 0\);')
        self.assertIn('footer_anim_tick(v, movie, UI_ROOT, hud, false,', gfx)
        for field in ('0x78', '0x5c0'):
            self.assertIn(f'UI_FIELD({field})->value, "visible", 2, hint != 0);', gfx, field)
        self.assertNotIn('g_showFooter', gfx)

    def test_the_footer_setting_row_is_gone(self):
        self.assertNotIn('Footer', (SRC / 'tables' / 'menu_settings.c').read_text())
        self.assertNotIn('g_showFooter', (SRC / 'pad.c').read_text())


if __name__ == '__main__':
    unittest.main()
