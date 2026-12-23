"""The 48 v0.6 row occurrences that lost their exact key in v0.7.1 keep a recorded disposition."""
from collections import Counter
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8"))


def keys(reference):
    return {row["key"] for row in reference["rows"]} | set(reference["unplaced"])


def literals(name):
    text = (ROOT / "LeonidaMenu/src/tables" / name).read_text(encoding="utf-8")
    text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
    return set(re.findall(r'"((?:[^"\\]|\\.)*)"', text))


class Reconcile(unittest.TestCase):
    def setUp(self):
        self.rows = load("data/parity/v0.7.1/reconcile.json")["rows"]
        self.old = keys(load("tests/portgen/fixtures/v0.6/rows.json"))
        self.new = keys(load("data/parity/v0.7.1/rows.json"))

    def test_every_lost_occurrence_has_one_disposition(self):
        self.assertEqual(Counter(r["status"] for r in self.rows),
                         {"relabelled": 8, "removed": 1, "unconfirmed": 39})
        self.assertEqual(len({(r["page"], r["old"]) for r in self.rows}), 48)
        for row in self.rows:
            self.assertIn(row["old"], self.old, row)
            self.assertNotIn(row["old"], self.new, row)
            self.assertTrue(row["note"], row)

    def test_relabels_are_release_keys_and_applied_to_the_menu(self):
        for row in self.rows:
            if row["status"] != "relabelled":
                continue
            self.assertIn(row["new"], self.new, row)
            self.assertNotIn(row["new"], self.old, row)
            self.assertTrue(row["tables"], row)
            for table in row["tables"]:
                self.assertIn(row["new"], literals(table), row)
                self.assertNotIn(row["old"], literals(table), row)

    def test_unconfirmed_rows_keep_their_label_and_removed_rows_are_gone(self):
        every = set().union(*(literals(p.name) for p in (ROOT / "LeonidaMenu/src/tables").glob("menu_*.c")
                              if p.name != "menu_objectdb.c"))
        for row in self.rows:
            if row["status"] == "removed":
                self.assertNotIn(row["old"], every, row)
            elif row["status"] == "unconfirmed":
                for table in row["tables"]:
                    self.assertIn(row["old"], literals(table), row)


if __name__ == "__main__":
    unittest.main()
