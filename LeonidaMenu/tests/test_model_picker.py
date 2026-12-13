"""Bodyguard "Pick model": de categorie- en modeltabellen moeten kloppen voordat de lijst iets toont.

De picker zelf is een dunne laag over de al geporte tabellen (tables/decoded.c): kModelCats met 17
categorieen en kModels met 1664 modellen. Wat hier wordt vastgepind is dat die twee tabellen op
elkaar aansluiten: elke categorie wijst binnen kModels, ze overlappen niet, en samen dekken ze alle
1664 modellen. Zonder die controle kan de lijst stilletjes leeg of verschoven zijn.
"""
import pathlib
import re
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
DECODED = SRC / 'tables' / 'decoded.c'


def category_rows():
    text = DECODED.read_text()
    start = text.index('const CategoryRow kModelCats[17]')
    body = text[start:text.index('};', start)]
    rows = []
    for line in body.splitlines():
        nums = re.findall(r'0x([0-9a-fA-F]+)u', line)
        if len(nums) == 4:
            rows.append(tuple(int(n, 16) for n in nums))
    return rows


class ModelPickerTest(unittest.TestCase):
    def test_seventeen_categories(self):
        self.assertEqual(len(category_rows()), 17)

    def test_categories_cover_the_model_table_once(self):
        rows = category_rows()
        seen = set()
        for text_offset, first, count, _hash in rows:
            self.assertLessEqual(first + count, 1664, 'categorie loopt voorbij kModels')
            span = set(range(first, first + count))
            self.assertFalse(seen & span, 'categorieen overlappen elkaar')
            seen |= span
        self.assertEqual(len(seen), 1664, 'samen moeten de categorieen alle modellen dekken')

    def test_name_offsets_are_inside_the_text_blob(self):
        rows = category_rows()
        blob = DECODED.read_text()
        size = int(re.search(r'const char kModelText\[(\d+)\]', blob).group(1))
        for text_offset, _first, _count, _hash in rows:
            self.assertLess(text_offset, size)

    def test_pages_do_not_collide_with_the_bodyguard_or_spooner_pages(self):
        header = (SRC / 'bodyguard_model_picker.h').read_text()
        cats = int(re.search(r'#define BMP_CATS_PAGE (\d+)', header).group(1))
        models = int(re.search(r'#define BMP_MODELS_PAGE (\d+)', header).group(1))
        self.assertEqual(models, cats + 1)
        for taken in range(66, 79):  # 66..72 Bodyguard, 73..78 Spooner
            self.assertNotIn(cats, (taken,))
            self.assertNotIn(models, (taken,))

    def test_the_bodyguard_row_links_to_the_picker(self):
        table = (SRC / 'tables' / 'menu_bodyguard.c').read_text()
        self.assertIn('.page = BMP_CATS_PAGE', table)
        self.assertNotIn('v0.6 p17 not ported', table)


if __name__ == '__main__':
    unittest.main(verbosity=2)
