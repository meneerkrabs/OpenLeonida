import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

from tools.parity.menu_source import inventory, rows

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools/parity"


class ArchiveTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.archive = self.root / "LeonidaMenu_v9.2.0.zip"
        self.version = self.root / "v9.2.0"

    def upload(self, language, config=""):
        with zipfile.ZipFile(self.archive, "w") as z:
            z.writestr("LeonidaMenu_v9.2.0/language.json", json.dumps(language))
            z.writestr("LeonidaMenu_v9.2.0/CONFIG.md", config)
            z.writestr("../other", "never extract this")

    def invoke(self, version="v9.2.0"):
        return subprocess.run([sys.executable, TOOLS / "import_reference.py", self.archive,
                               "--version", version, "--data-dir", self.root],
                              capture_output=True, text=True)

    def test_exact_english_keys_and_independent_pages(self):
        self.upload({"_about": "ignored", "God mode": "translated", " part ": "",
                     "New toggle": ""}, "| `newToggle` | Future: New toggle |\n"
                     "| `godMode` | Self Menu: God mode |\n")
        result = self.invoke()
        self.assertEqual(result.returncode, 0, result.stderr)
        output = self.version / "rows.json"
        raw = output.read_bytes()
        ref = json.loads(raw)
        self.assertEqual(ref["key_count"], 3)
        self.assertEqual(ref["unplaced"], [" part "])
        rows = {(r["page"], r["key"]): r for r in ref["rows"]}
        self.assertEqual(rows["Self Menu", "God mode"]["config"], "godMode")
        self.assertEqual(rows["Vehicle Menu", "God mode"]["source"], "v0.6 hint")
        self.assertEqual(rows["Future", "New toggle"]["source"], "CONFIG.md")
        self.assertEqual(self.invoke("9.2.0").returncode, 0)
        self.assertEqual(output.read_bytes(), raw)
        self.assertFalse((self.root / "other").exists())

    def test_bad_version_or_schema_does_not_overwrite(self):
        self.upload({"God mode": ""})
        self.assertNotEqual(self.invoke("v9.2.1").returncode, 0)
        self.assertNotEqual(self.invoke("../v9.2.0").returncode, 0)
        self.upload({"God mode": {"nested": 1}})
        self.assertNotEqual(self.invoke().returncode, 0)
        self.assertFalse((self.version / "rows.json").exists())


class SourceTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.src = self.root / "LeonidaMenu/src"
        self.tables = self.src / "tables"
        self.tables.mkdir(parents=True)
        (self.root / "tools").mkdir()
        (self.root / "tests/data").mkdir(parents=True)
        self.backlog = self.root / "tests/data/v06_rows.csv"
        self.backlog.write_text("table,label,status,module,handler\nkMain,Other,blocked,,\n")
        (self.root / "tools/translations_en.tsv").write_text("kPlaceText\ta\tLost\n")
        (self.tables / "menu_objectdb.c").write_text('const char *name = "Lost";')
        (self.src / "items.c").write_text("*item = kPages[page].items[index];")
        (self.src / "pad.c").write_text('''
            if (item.type == 1) push(item.page);
            switch (item->action) { case 200: settings_save(); return; }
        ''')
        self.menu = self.tables / "menu_pages.c"
        self.menu.write_text(r'''
            const MenuItem kMain[] = {
                {1, 84, 0, 0, 0, "Self\040Menu", 0},
                /* {.type=1, .page=8, .label="Lost"}, */
                {.type=2, .label="Not consumed", .value=&g_lost},
                {.type=2, .label="Switch", .value=&g_used},
                {.type=0, .label="Save", .action=200},
                {.type=0, .label="Not available", .action=ACTION_UNAVAILABLE},
                /* effect: needs more work */
                TOGGLE("Maybe", g_used),
                {.type=6, .label="Heading"},
            };
            const MenuPage kPages[] = { { kMain, 8u } };
        ''')
        (self.src / "self_effects.c").write_text('if (g_used) apply(); /* g_lost */')

    def test_scoped_evidence_not_just_any_literal(self):
        index = inventory(self.root)

        def lookup(label):
            return index.get(("Main Menu", label), {}).get("status")

        self.assertEqual(lookup("Self Menu"), "implemented")
        self.assertEqual(lookup("Switch"), "implemented")
        self.assertEqual(lookup("Save"), "implemented")
        self.assertEqual(lookup("Not available"), "missing")
        self.assertEqual(lookup("Not consumed"), "unknown")
        self.assertEqual(lookup("Maybe"), "unknown")
        self.assertNotIn(("Vehicle Menu", "Switch"), index)
        self.assertIsNone(lookup("Lost"))
        self.assertIsNone(lookup("Heading"))

    def test_header_rows_and_character_literals(self):
        (self.src / "world_rest_menu.h").write_text(
            '#define WORLD_REST_ROOT_ROWS \\\n{.type=1, .page=8, .label="Clear area"},\n')
        self.menu.write_text(self.menu.read_text().replace("kMain", "kWorld").replace(
            '/* {.type=1, .page=8, .label="Lost"}, */', 'WORLD_REST_ROOT_ROWS'))
        (self.src / "self_effects.c").write_text("if (c == '\"') return; if (g_used) apply();")
        index = inventory(self.root)
        self.assertEqual(index["World Menu", "Switch"]["status"], "implemented")
        self.assertEqual(index["World Menu", "Clear area"]["status"], "implemented")

    def test_no_handler_or_registration_is_not_implemented(self):
        (self.src / "pad.c").write_text("/* case 200: settings_save(); */")
        self.assertEqual(inventory(self.root)["Main Menu", "Save"]["status"], "unknown")
        (self.src / "items.c").write_text("// no dispatch")
        self.assertEqual(inventory(self.root)["Main Menu", "Switch"]["status"], "unknown")

    def weapon_family(self, header, entry="weapon_menu_action(", handler=None):
        """Rows whose action a header names, dispatched by their family's own handler as the real weapon menu does."""
        (self.src / "weapon_menu.h").write_text(header)
        (self.tables / "menu_weapon.c").write_text(r'''
            const MenuItem kWeaponMenu[] = {
                {.type = 0, .action = 41, .arg = 1, .label = "Max ammo"},
                {.type = 0, .action = 53, .arg = 2, .label = "Type weapon name"},
            };
        ''')
        (self.src / "weapon_menu.c").write_text(handler or (
            'static const MenuPage kWeaponPages[] = {{90, 2, kWeaponMenu, "Weapon Menu"}};\n'
            'int weapon_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);\n'
            'int weapon_menu_action(unsigned action, int32_t arg)\n{\n'
            '    switch (action) {\n    case WEAPON_ACTION_AMMO: return request(arg);\n'
            '    case WEAPON_ACTION_TYPE: return request(arg);\n    }\n    return 0;\n}\n'))
        (self.src / "items.c").write_text('*item = kPages[page].items[index];\nif (weapon_menu_item(page, index, item, label)) return 1;')
        (self.src / "pad.c").write_text('if (item.type == 1) push(item.page);\n'
                                      'if (g_page == 90) { if (!' + entry + 'g_page, item->action, item->arg)) return; }\n')
        return inventory(self.root)

    def test_named_action_constants_count_when_defined_once(self):
        enum = 'enum { WEAPON_ACTION_AMMO = 41, WEAPON_ACTION_TYPE = 53 };\n'
        index = self.weapon_family(enum)
        self.assertEqual(index["Weapon Menu", "Max ammo"]["reason"], "action 41 in weapon_menu.c")
        self.assertEqual(index["Weapon Menu", "Type weapon name"]["status"], "implemented")
        for header in ('', enum + '#define WEAPON_ACTION_AMMO 42\n', '#define WEAPON_ACTION_AMMO (41 + 1)\n'):
            index = self.weapon_family(header)
            self.assertEqual(index["Weapon Menu", "Max ammo"]["status"], "unknown", header)
            self.assertEqual(index["Weapon Menu", "Max ammo"]["reason"], "no matching action dispatch")
        index = self.weapon_family('#define WEAPON_ACTION_AMMO (41) /* v0.6 id */\n')
        self.assertEqual(index["Weapon Menu", "Max ammo"]["status"], "implemented")

    def test_family_queue_is_a_dispatch_entry_only_for_its_own_handler(self):
        enum = 'enum { WEAPON_ACTION_AMMO = 41, WEAPON_ACTION_TYPE = 53 };\n'
        guard = ('static const MenuPage kWeaponPages[] = {{90, 2, kWeaponMenu, "Weapon Menu"}};\n'
                 'static int command_known(unsigned action) { if (action != WEAPON_ACTION_AMMO) return 0; return 1; }\n'
                 'int weapon_menu_enqueue(int32_t page, unsigned action, int32_t arg) { return command_known(action); }\n')
        index = self.weapon_family(enum, entry="weapon_menu_enqueue(", handler=guard)
        self.assertEqual(index["Weapon Menu", "Max ammo"]["status"], "implemented")
        self.assertEqual(index["Weapon Menu", "Type weapon name"]["status"], "unknown")
        index = self.weapon_family(enum, entry="weapon_menu_post(", handler=guard)
        self.assertEqual(index["Weapon Menu", "Max ammo"]["status"], "unknown")
        # Reading headers must not thin the inline pages or the other tables.
        self.assertEqual(index["Main Menu", "Self Menu"]["status"], "implemented")

    def patches_family(self, keep_label=True, wrong_name=False):
        """VI-Patches style aliases: the item() function hands out a kPostFx row under the row's own label."""
        self.menu.write_text(self.menu.read_text() + r'''
            const MenuItem kPostFx[] = {
                {.type = 6, .label = "Screen"}, /* a header: the C indices still count it */
                {.type = 2, .label = "No dark edges", .value = &g_used},
                {.type = 2, .label = "No vignette", .value = &g_lost},
            };
        ''')
        (self.tables / "menu_patches.c").write_text(r'''
            const MenuItem kPatches[] = {
                {.type = 6, .label = "Visual"},
                {.type = 2, .label = "Direct", .value = &g_used},
                {.label = "Alias used"},
                {.label = "Alias unconsumed"},
                {.label = "No case"},
            };
        ''')
        (self.src / "patches_menu.c").write_text(
            'static const MenuPage kPatchesPages[] = {{95, 5, kPatches, "VI-Patches Menu"}};\n'
            'int patches_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);\n'
            'int patches_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)\n{\n'
            '    const MenuPage* p = kPatchesPages;\n'
            '    int alias = -1;\n'
            '    switch (row) {\n'
            '    case 2: ' + ('other' if wrong_name else 'alias') + ' = 1; break;\n'
            '    case 3: alias = 2; break;\n'
            '    }\n'
            '    if (alias >= 0) {\n'
            '        *item = kPostFx[alias];\n'
            + ('        item->label = p->items[row].label;\n' if keep_label else '') +
            '        return 1;\n'
            '    }\n'
            '    *item = p->items[row];\n'
            '    return 1;\n}\n')
        (self.src / "items.c").write_text('*item = kPages[page].items[index];\nif (patches_menu_item(page, index, item, label)) return 1;')
        return inventory(self.root)

    def test_alias_rows_inherit_the_copied_rows_evidence(self):
        index = self.patches_family()
        self.assertEqual(index["VI-Patches Menu", "Alias used"]["reason"], "g_used in self_effects.c")
        self.assertEqual(index["VI-Patches Menu", "Alias unconsumed"]["reason"], "no state consumer found")
        self.assertEqual(index["VI-Patches Menu", "No case"]["reason"], "no static action")
        self.assertEqual(index["VI-Patches Menu", "Direct"]["status"], "implemented")
        self.assertNotIn(("VI-Patches Menu", "Visual"), index)
        self.assertEqual(index["VI-Patches Menu", "Alias used"]["reason"], "g_used in self_effects.c")
        index = self.patches_family(keep_label=False)  # a redirect, not an alias: the label is not kept
        self.assertEqual(index["VI-Patches Menu", "Alias used"]["reason"], "no static action")
        index = self.patches_family(wrong_name=True)   # a case that assigns another variable maps nothing
        self.assertEqual(index["VI-Patches Menu", "Alias used"]["reason"], "no static action")
        self.assertEqual(index["VI-Patches Menu", "Alias unconsumed"]["reason"], "no state consumer found")
        # The generator reads the same rows and delegates only label-only patch rows: no bookkeeping keys may leak.
        shapes = [sorted(row) for table, key, row, _, _ in rows((self.tables / "menu_patches.c").read_text())]
        self.assertIn(["label"], shapes)
        indexed = [found for found in rows((self.tables / "menu_patches.c").read_text(), with_index=True)]
        # rows() does not yield the header at C index 0, but the index of every yielded row still counts it.
        self.assertEqual([found[5] for found in indexed], [1, 2, 3, 4])
        self.assertEqual([found[1] for found in indexed][1], "Alias used")

    def make_ref(self, tag="v9.2.0"):
        data = self.root / "data/parity" / tag
        data.mkdir(parents=True)
        labels = ["Switch", "Save", "Lost", "Not consumed"]
        ref = dict(schema=1, version=tag, key_count=len(labels) + 1, unplaced=["fragment "],
                   rows=[dict(page="Main Menu", key=s, source="reviewed hint") for s in labels])
        (data / "rows.json").write_text(json.dumps(ref))
        return data

    def check(self, *args, expected=0):
        result = subprocess.run([sys.executable, TOOLS / "check_parity.py", "--root", self.root,
                                 *args], capture_output=True, text=True)
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        return result.stdout

    def test_report_gains_from_c_consumers_not_owner_descriptors(self):
        data = self.make_ref()
        self.check("--version", "9.2.0", "--write-baseline")
        original = (data / "baseline.json").read_bytes()
        out = self.root / "build/parity/v9.2.0"
        (self.src / "mdsl_routes.inc").write_text(
            'MD_LINK(kMain, "Main Menu", "Lost", 0, 84, 0)\n'
            'MD_ACTION(kMain, "Main Menu", "Not consumed", 0, 58, 257, SELF)\n')
        self.check()
        self.assertEqual(json.loads((out / "report.json").read_text())["totals"]["implemented"], 2)
        (self.src / "mdsl_actions.c").write_text('if (g_lost) apply();')
        self.check()
        report = json.loads((out / "report.json").read_text())
        self.assertEqual(report.get("gains"), [{"page": "Main Menu", "key": "Not consumed"}])
        self.assertEqual(report["regressions"], [])
        self.assertIn("Gained: Main Menu / Not consumed", (out.parent / "summary.md").read_text())
        self.assertEqual((data / "baseline.json").read_bytes(), original)

    def test_loss_not_offset_by_gain_and_reports_even_on_red(self):
        self.make_ref()
        self.check("--version", "9.2.0", "--write-baseline")
        self.check("--min-coverage", "50")
        self.check("--min-coverage", "50.01", expected=1)
        self.menu.write_text(self.menu.read_text().replace('"Save"', '"Lost"'))
        self.check(expected=1)
        out = self.root / "build/parity/v9.2.0"
        report = json.loads((out / "report.json").read_text())
        self.assertEqual(report["regressions"], [{"page": "Main Menu", "key": "Save"}])
        self.assertEqual(report.get("gains"), [{"page": "Main Menu", "key": "Lost"}])
        self.assertEqual(report["totals"], {"implemented": 2, "missing": 1, "unknown": 1})
        self.assertEqual(report["pages"]["Main Menu"]["status"], "unknown")
        self.assertIn("Save", (out / "report.md").read_text())
        self.assertIn("FAIL", (out.parent / "summary.md").read_text())

    def test_all_versions_missing_baseline_and_reference_drift(self):
        data = self.make_ref()
        self.make_ref("v9.3.0")
        self.check("--version", "9.3.0", "--write-baseline")
        self.check(expected=1)
        self.assertTrue((self.root / "build/parity/v9.3.0/report.md").exists())
        self.check("--version", "9.2.0", "--write-baseline")
        self.check()
        path = data / "rows.json"
        path.write_text(path.read_text().replace("fragment ", "changed"))
        self.check(expected=1)
        self.check("--version", "9.3.0")

    def test_empty_version_list_and_invalid_threshold_fail_closed(self):
        self.check(expected=2)
        self.check("--min-coverage", "nan", expected=2)

    def test_worklist_blocks_false_positives_and_checks_handler(self):
        self.backlog.write_text("table,label,status,module,handler\n"
                                "kMain,Save,blocked,,\n"
                                "kMain,Switch,ported,self_effects,my_tick\n")
        index = inventory(self.root)
        self.assertEqual(index["Main Menu", "Save"]["status"], "unknown")
        self.assertEqual(index["Main Menu", "Switch"]["status"], "unknown")
        (self.src / "self_effects.c").write_text("void my_tick(void) { if (g_used) apply(); }")
        self.assertEqual(inventory(self.root)["Main Menu", "Switch"]["status"], "implemented")

    def test_dynamic_page_does_not_match_another_page(self):
        (self.src / "items.c").write_text(
            '*item=kPages[page].items[index];\ncase 47: {\n'
            '*item=(MenuItem){.type=0, .action=200, .label="Reload folder"};\n}\n'
            'case 48: { *item=(MenuItem){.type=0,.action=200,.label="Other"}; }')
        index = inventory(self.root)
        self.assertEqual(index["Saved locations", "Reload folder"]["status"], "implemented")
        self.assertNotIn(("Saved locations", "Other"), index)

    def test_handler_loss_and_empty_baseline_are_red(self):
        folder = self.make_ref()
        self.check("--version", "9.2.0", "--write-baseline")
        (self.src / "self_effects.c").write_text("/* g_used */")
        self.check(expected=1)
        report = json.loads((self.root / "build/parity/v9.2.0/report.json").read_text())
        self.assertEqual(report["regressions"], [{"page": "Main Menu", "key": "Switch"}])
        base = folder / "baseline.json"
        old = json.loads(base.read_text())
        old["implemented"] = {}
        base.write_text(json.dumps(old))
        self.check(expected=1)
