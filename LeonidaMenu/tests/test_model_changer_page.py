"""Model Changer (v0.6 p17): de bedrading van de categorielijst en de modellenlijst.

p17 is in v0.6 een dynamische pagina: 17 categorieen die elk naar p18 springen, waar de modellen
van die categorie staan. Deze test pint de vier schakels die daarvoor in deze menu nodig zijn,
zodat een latere opruiming niet stil een van hen kan weghalen:

  1. de paginamasker in items.c laat 17 en 18 door naar de dynamische tak
  2. items.c bouwt voor die pagina's de categorie- en modelrijen
  3. pad.c zet bij het openen van 18 de gekozen categorie (g_modelCat)
  4. pad.c geeft pagina 18 het aantal modellen van die categorie, en pagina 17 de 17 categorieen

Het is een bedradingstest: hij bewijst niet dat het spel het model ook echt wisselt, want dat is
de bestaande actie 16 (g_mdlIdx/g_mdlReq) en die is al door de bestaande tests gedekt.
"""
import pathlib
import re
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ITEMS = SRC / 'items.c'
PAD = SRC / 'pad.c'
PAGES = SRC / 'tables' / 'menu_pages.c'
DECODED = SRC / 'tables' / 'decoded.c'


class ModelChangerPage(unittest.TestCase):
    def test_page_17_is_in_the_dynamic_mask(self):
        text = ITEMS.read_text()
        mask = re.search(r'UINT64_C\((0x[0-9a-fA-F]+)\)\s*\|\s*\(UINT64_C\(1\) << 47\)', text)
        self.assertIsNotNone(mask, 'de dynamische maskerregel is veranderd')
        value = int(mask.group(1), 16)
        self.assertTrue((value >> 17) & 1, 'pagina 17 moet dynamisch zijn')
        self.assertTrue((value >> 18) & 1, 'pagina 18 moet dynamisch zijn')

    def test_items_builds_both_pages(self):
        text = ITEMS.read_text()
        self.assertRegex(text, r'case 12:\s*\n\s*case 14:\s*\n\s*case 17:')
        self.assertIn('&kModelCats[index]', text)
        self.assertIn('kModels[n]', text)
        self.assertIn('item->action = 16', text)

    def test_pad_remembers_the_category_and_counts_the_models(self):
        text = PAD.read_text()
        self.assertIn('case 18: g_modelCat = arg; goto special;', text)
        self.assertIn('case 18: return kModelCats[g_modelCat].count;', text)

    def test_seventeen_categories_and_1664_models(self):
        pages = PAGES.read_text()
        counts = re.findall(r'\{\s*0,\s*17u\s*\}', pages)
        self.assertTrue(counts, 'kPages[17] moet 17 rijen tellen')
        rows = len(re.findall(r'\{\s*0x[0-9a-f]+u,\s*0x[0-9a-f]+u,\s*0x[0-9a-f]+u,\s*0x[0-9a-f]+u\s*\}',
                              DECODED.read_text()[DECODED.read_text().index('kModelCats[17]'):][:2000]))
        self.assertEqual(rows, 17)
        self.assertIn('kModels[1664]', (SRC / 'tables.h').read_text())


if __name__ == '__main__':
    unittest.main(verbosity=2)
