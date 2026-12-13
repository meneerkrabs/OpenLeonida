"""The menu draws no branding: no "Leonida" header, no website line, no footer credit."""

import pathlib
import unittest

SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'


class Branding(unittest.TestCase):
    def test_no_branding_strings_are_drawn(self):
        gfx = (SRC / 'gfx_tick.c').read_text()
        for text in ('Made By AlexZero', 'goodfeelings.cc', '"Leonida"'):
            self.assertNotIn(text, gfx, text)

    def test_header_and_footer_fields_are_forced_hidden(self):
        gfx = (SRC / 'gfx_tick.c').read_text()
        for field in ('0x48', '0xd8', '0x1270', '0x78', '0x108'):
            self.assertIn(f'UI_FIELD({field})', gfx, field)
        self.assertIn('bool footer_visible = false;', gfx)
        self.assertNotIn('g_showFooter', gfx)

    def test_the_footer_setting_row_is_gone(self):
        self.assertNotIn('Footer', (SRC / 'tables' / 'menu_settings.c').read_text())
        self.assertNotIn('g_showFooter', (SRC / 'pad.c').read_text())


if __name__ == '__main__':
    unittest.main()
