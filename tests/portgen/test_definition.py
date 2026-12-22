"""Full-inventory contract, independent of the delta and of in-game effects."""
import importlib
import json
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools/portgen"
REF = ROOT / "data/parity/v0.7.1/rows.json"


def load(path):
    return json.loads(path.read_bytes())


def pair(item):
    return item["page"], item["key"]


class DefinitionTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name)
        self.folder = self.out / "v0.7.1/definition"
        self.cli = [sys.executable, TOOLS / "portgen.py", "--out", self.out, "--version", "v0.7.1"]

    def generate(self, *args):
        subprocess.run([*self.cli, *args], check=True, capture_output=True)
        self.assertTrue((self.folder / "definition.json").is_file())
        self.rows = {pair(row): row for row in load(self.folder / "definition.json")["rows"]}

    def load_portgen(self):
        sys.path.insert(0, str(TOOLS))
        self.addCleanup(sys.path.remove, str(TOOLS))
        return importlib.import_module("portgen")

    def without_owners(self, *, aliases_only=False):
        # Exercise the original fallback adapters and recipes even when this
        # release has a compiled binding. Keep them out of the shipped sidecar.
        portgen = self.load_portgen()
        dest = self.out / "fallback"
        owners = portgen.definition.pack.OWNERS
        retained = {k: v for k, v in owners.items() if aliases_only and v[0] != "toggle"}
        with patch.dict(owners, retained, clear=True):
            portgen.definition.emit(dest, load(REF), portgen.parity.inventory(ROOT))
        return dest, {pair(r): r for r in load(dest / "definition.json")["rows"]}

    def test_exact_release_even_without_delta(self):
        old = self.out / "old.json"
        old.write_text(REF.read_text().replace('"v0.7.1"', '"v0.7.0"'))
        self.generate("--previous", old)
        self.assertFalse(load(self.folder.parent / "todo.json")["items"])
        expected = {pair(r) for r in load(REF)["rows"]}
        self.assertEqual(len(expected), 930)
        self.assertEqual(set(self.rows), expected)
        self.assertEqual([pair(x) for x in load(self.folder / "cases.json")], sorted(expected))
        report = load(self.folder / "coverage.json")
        self.assertEqual(report["rows"], 930)
        self.assertEqual(report["kinds"]["mdsl"], 824)
        self.assertEqual(report["mdsl_notices"], {"disabled": 103, "view_only": 3})
        self.assertEqual(report["mdsl_classified"], 930)
        self.assertEqual(report["mdsl"]["owner_action"], 101)
        self.assertEqual(report["mdsl"]["owner_link"], 35)
        self.assertEqual(report["mdsl"]["owner_browser"], 4)
        self.assertEqual(report["mdsl"]["owner_status"], 22)
        self.assertEqual(report["mdsl"]["native_call"], 8)
        self.assertEqual(sum(report["kinds"].values()), 930)
        self.assertEqual(report["unreachable"], [])
        self.assertEqual(self.rows["Settings", "Saved settings"]["action"]["op"], "owner_status")
        self.assertEqual(self.rows["Saved locations", "Save current position"]["action"]["op"], "owner_action")
        self.assertEqual(self.rows["Teleport Menu", "Save current position"]["action"],
                         {"op": "owner_action", "args": []})
        for p, code in [(("Mission Replay", "Chapter 1"), "blocked"),
                        (("Weapon Menu", "Give as pickup"), "new_action_type")]:
            action = self.rows[p]["action"]
            self.assertEqual(action["op"], "final-unresolved")
            self.assertEqual(action["code"], code)
            self.assertTrue(action["reason"].strip())
            self.assertFalse(action["enabled"])

    def test_installed_notices_do_not_replace_offline_decisions(self):
        self.generate()
        definition = self.load_portgen().definition
        notices = {p: r["mdsl_notice"] for p, r in self.rows.items() if "mdsl_notice" in r}
        self.assertEqual(set(notices), set(definition.pack.NOTICES))
        self.assertEqual(len(notices), 106)
        for p, (op, reason) in definition.pack.NOTICES.items():
            self.assertEqual(notices[p], dict(op=op, reason=reason, args=[]))
            self.assertIn(self.rows[p]["kind"], ("menu_dispatch", "final-unresolved"))
        self.assertEqual(self.rows["Weather Menu", "Clouds"]["kind"], "menu_dispatch")
        self.assertEqual(self.rows["Mission Replay", "Chapter 1"]["kind"], "final-unresolved")
        ref = load(REF)
        pages = definition.mdsl.classify(ref)["pages"]
        notices["Weather Menu", "Clouds"]["reason"] = "edited"
        rows = list(self.rows.values())
        (self.folder / "definition.json").write_text(json.dumps(dict(schema=1, version=ref["version"], rows=rows)))
        (self.folder / "cases.json").write_text(json.dumps([definition.case(r) for r in rows]))
        with self.assertRaisesRegex(ValueError, "MDSL notice drift"):
            definition.verify(self.folder, ref, pages)

    def test_scoped_dynamic_dispatch_and_macro_arguments(self):
        self.generate()
        _, fallback = self.without_owners()
        self.assertEqual(fallback["Settings", "Saved settings"]["action"]["mode"], "display")
        self.assertEqual(fallback["Saved locations", "Save current position"]["action"]["action"], 206)
        self.assertFalse(fallback["Self Menu", "Full heal"]["action"]["enabled"])
        self.assertIn("menu_self.c:", fallback["Self Menu", "Full heal"]["action"]["reason"])
        for page, key, src, op, arg in [
                ("Garage slot", "Clear this slot", 186, 51, 4),
                ("Garage slot", "Save current car here", 186, 51, 2),
                ("Garage slot", "Spawn saved car", 186, 51, 3),
                ("Towing", "Tow hook (large)", 78, 228, 17),
                ("Remove Entities", "Delete last object", 75, 222, 1),
                ("Animations Menu", "Stop animation", 67, 53, 5),
                ("Player Model Menu", "Back to my character", 136, 50, 2),
                ("View & Camera", "Reset FOV", 98, 59, 0)]:
            with self.subTest(page=page, key=key):
                a = fallback[page, key]["action"]
                expected = "menu_dispatch" if key == "Save current car here" else "owner_action"
                self.assertEqual(self.rows[page, key]["action"]["op"], expected)
                self.assertEqual(a["op"], "menu_dispatch")
                self.assertEqual((a["source"], a["action"], a["arg"]), (src, op, arg))
        binary = self.out / "dispatch"
        subprocess.run([os.getenv("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", ROOT / "LeonidaMenu/src",
                        self.folder / "test_dispatch.c", "-o", binary], check=True)
        subprocess.run([binary], check=True)

    def test_patch_aliases_resolve_only_as_live_toggles(self):
        self.generate()
        _, fallback = self.without_owners()
        for key in ("No Dark Edges", "No Vignette", "No depth of field", "No lens flare"):
            self.assertEqual(self.rows["VI-Patches Menu", key]["action"], {"op": "toggle", "args": []})
            row = fallback["VI-Patches Menu", key]
            self.assertEqual(row["kind"], "menu_dispatch")
            a = row["action"]
            self.assertEqual((a["source"], a["type"], a["handler"], a["argument"]),
                             (104, 2, "change", "live_widget"))
            self.assertIn("kPostFx", a["reason"])

    def test_weather_config_selects_only_the_clouds_choice(self):
        self.generate()
        p = ("Weather Menu", "Clouds")
        a = self.rows[p]["action"]
        self.assertEqual(a["op"], "menu_dispatch")
        self.assertEqual((a["source"], a["type"], a["action"], a["argument"]), (30, 4, 0, "live_widget"))
        self.assertIn("weatherClouds", a["reason"])
        portgen = self.load_portgen()
        ref = load(REF)
        next(r for r in ref["rows"] if pair(r) == p).pop("config")
        folder = self.out / "without-config"
        portgen.definition.emit(folder, ref, portgen.parity.inventory(ROOT))
        row = next(r for r in load(folder / "definition.json")["rows"] if pair(r) == p)
        self.assertEqual(row["action"]["code"], "ambiguous")
        self.assertFalse(row["action"]["enabled"])

    def test_selected_owner_dispatch_uses_real_tables(self):
        self.generate()
        for key, args in [("Max all", [1, 9]), ("Reset profile", [2, 10])]:
            a = self.rows["Stats Menu", key]["action"]
            self.assertEqual(a["op"], "menu_dispatch")
            self.assertEqual((a["source"], a["action"], a["argument"], a["allowed_args"]),
                             (97, 44, "selected_variant", args))
        src = ROOT / "LeonidaMenu/src"
        dest, _ = self.without_owners(aliases_only=True)
        # Compile the real shared tables without linking unrelated menu modules.
        text = (src / "tables/menu_pages.c").read_text()
        tables = self.out / "shared.c"
        with tables.open("w") as f:
            f.write('#include "tables.h"\n#include "globals.h"\n')
            for name in ("kWxWind", "kWxClouds", "kWeatherPage", "kPostFx"):
                start = text.index(f" {name}[")
                f.write(text[text.rindex("\n", 0, start):text.index("\n};", start) + 3] + "\n")
        probe = self.out / "owners"
        subprocess.run([os.getenv("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror", "-D__attribute__(x)=",
                        "-I", dest, "-I", src, Path(__file__).with_name("live_owners.c"), tables,
                        src / "stats_menu.c", src / "tables/menu_stats.c", src / "patches_menu.c",
                        src / "tables/menu_patches.c", src / "patches_effects.c",
                        src / "mission_replay.c", src / "tables/mission_replay_data.c",
                        ROOT / "LeonidaMenu/tests/fx_host_stub.c", "-o", probe], check=True)
        subprocess.run([probe], check=True)

    def test_live_selection_does_not_override_source_veto_or_drift(self):
        portgen = self.load_portgen()
        actions = portgen.actions
        catalog = actions.catalog(ROOT)
        _, bindings, blocked, _ = catalog
        blocked["kPostFx", "No vignette"] = "target veto"
        blocked["kStatsRows", "Max health"] = "owner veto"
        bindings["Stats Menu", "Max all"][0][1]["arg"] = "10"
        bindings["Stats Menu", "Max focus"].append(bindings["Stats Menu", "Max focus"][0])
        self.folder.parent.mkdir()
        with patch.object(actions, "catalog", return_value=catalog), patch.dict(portgen.definition.pack.OWNERS, clear=True):
            portgen.definition.emit(self.folder, load(REF), portgen.parity.inventory(ROOT))
        rows = {pair(row): row for row in load(self.folder / "definition.json")["rows"]}
        for p in [("VI-Patches Menu", "No Vignette"), ("Stats Menu", "Max health"),
                  ("Stats Menu", "Max all"), ("Stats Menu", "Max focus")]:
            self.assertEqual(rows[p]["kind"], "unresolved")
            self.assertIs(rows[p]["action"]["enabled"], False)

    def test_existing_fixed_dispatches_stay_page_scoped(self):
        self.generate()
        fixed = {p: (a["source"], a["handler"], a["target"], a["action"], a["arg"])
                 for p, row in self.rows.items() for a in [row["action"]]
                 if row["kind"] == "menu_dispatch" and a["argument"] == "fixed"}
        self.assertEqual(fixed, {
            ("Garage slot", "Save current car here"): (186, "run_action", 0, 51, 2),
            ("Jason", "Ready outfits"): (139, "pad_enter", 20, 0, 3),
            ("Lucia", "Ready outfits"): (140, "pad_enter", 20, 0, 2),
            ("Outfit slot", "Ready outfits"): (187, "pad_enter", 20, 0, 4),
            ("Ped god mode", "Pick nearby peds"): (151, "pad_enter", 153, 0, 0),
        })
        report = load(self.folder / "coverage.json")
        self.assertEqual(report["handlers"], {"change": 6, "pad_enter": 4, "run_action": 3})
        self.assertEqual(report["arguments"], {"fixed": 5, "live_widget": 6, "selected_variant": 2})

    def test_review_is_release_specific_and_checked_independently_of_cases(self):
        self.generate()
        portgen = self.load_portgen()
        definition = portgen.definition
        ref = load(REF)
        pages = definition.mdsl.classify(ref)["pages"]
        item = self.rows["Vehicle Menu", "Clear this slot"]
        self.assertIn("123", item["action"]["reason"])
        self.assertEqual(self.rows["Garage slot", "Clear this slot"]["kind"], "mdsl")
        rows = list(self.rows.values())
        original = item["action"]
        for change, error in [({"reason": "other"}, "unreviewed"), ({"enabled": True}, "missing refusal")]:
            item["action"] = dict(original, **change)
            (self.folder / "definition.json").write_text(json.dumps(dict(schema=1, version=ref["version"], rows=rows)))
            (self.folder / "cases.json").write_text(json.dumps([definition.case(r) for r in rows]))
            with self.assertRaisesRegex(ValueError, error):
                definition.verify(self.folder, ref, pages)
        evidence = portgen.parity.inventory(ROOT)
        with patch.object(definition, "refusals", return_value={pair(item): ("blocked", "wrong code")}):
            with self.assertRaisesRegex(ValueError, "stale refusal"):
                definition.emit(self.out / "stale", ref, evidence)
        folder = self.out / "future"
        definition.emit(folder, dict(ref, version="v999.0.0"), evidence)
        future = load(folder / "coverage.json")
        self.assertEqual(future["kinds"]["final-unresolved"], 0)
        self.assertEqual(future["unresolved"], load(self.folder / "coverage.json")["final-unresolved"])

    def test_hash_recipes_are_scoped_and_disabled_on_missing_metadata(self):
        self.generate()
        dest, fallback = self.without_owners()
        recipes = {p: r for p, r in fallback.items() if r["kind"] == "run_lua_script"}
        self.assertEqual(len(recipes), 11)
        self.assertFalse(any(r["kind"] == "run_lua_script" for r in self.rows.values()))
        self.assertIn(("Vehicle Menu", "Fix engine"), recipes)
        self.assertIn(("Body, look, sound", "Clear blood"), recipes)
        self.assertIn(("Wanted Level Menu", "Clear wanted level"), recipes)
        self.assertNotIn(("Self Menu", "Full heal"), recipes)
        for p, row in recipes.items():
            with self.subTest(pair=p):
                self.assertEqual(row["when"], "scripts_enabled")
                a = row["action"]
                self.assertEqual(self.rows[p]["action"], {"op": "owner_action", "args": []})
                code = (dest / a["source"]).read_text()
                self.assertIn("vise.native.available()", code)
                self.assertEqual(code.count("vise.native.call("), len(a["calls"]))
                for call in a["calls"]:
                    self.assertRegex(call["hash"], "^0x[0-9A-F]{16}$")
                    self.assertIn(f'vise.native.call("{call["hash"]}", "{call["abi"]}"', code)
        self.assertEqual([c["hash"] for c in recipes["Vehicle Menu", "Fix engine"]["action"]["calls"]],
                         ["0x6471F11FF69D8A77", "0xE5D157829F6B52FE", "0x74B9AB107423A466"])
        for page in ("Alien & UFO", "Post Effects Camera Menu"):
            self.assertEqual(recipes[page, "Clear effect"]["action"]["calls"],
                             [{"hash": "0x29CB6E04F1C0B50D", "abi": "->"}])
        for key in ("+1 hour", "-1 hour"):
            self.assertEqual(recipes["Time Menu", key]["action"]["calls"][-1]["hash"], "0x04D21127C5AD3A60")
        bad = self.out / "index.json"
        bad.write_text('{"rows": []}')
        failed = subprocess.run([*self.cli, "--native-index", bad], text=True, capture_output=True)
        self.assertNotEqual(failed.returncode, 0)
        self.assertIn("native index", failed.stderr)
        self.assertTrue((self.folder / "definition.json").exists())

    def test_gate_compares_reference_not_totals_or_self_report(self):
        self.generate()
        checker = TOOLS / "check_definition.py"
        self.assertTrue(checker.exists())
        command = [sys.executable, checker, self.folder, "--reference", REF]
        good = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(good.returncode, 0, good.stderr)
        self.assertIn("930/930", good.stdout)
        path = self.folder / "definition.json"
        full = load(path)
        rows = full["rows"]
        missing = [*rows[:-1], rows[0]]
        item = next(x for x in rows if x["kind"] == "final-unresolved")
        blank = dict(item, action=dict(item["action"], reason=" "))
        for broken in (rows[:-1], missing, [blank if r == item else r for r in rows]):
            path.write_text(json.dumps(dict(full, rows=broken)))
            bad = subprocess.run(command, capture_output=True)
            self.assertNotEqual(bad.returncode, 0)
        path.write_text(json.dumps(full, ensure_ascii=False, indent=2) + "\n")
        for name in ("cases.json", "coverage.json", "menu_rows.h"):
            with self.subTest(name=name):
                file = self.folder / name
                saved = file.read_bytes()
                file.unlink()
                self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
                file.write_bytes(saved)
        script = self.folder / "scripts/fix.luau"
        script.parent.mkdir(exist_ok=True)
        script.write_text("return function() return true end\n")
        self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
        script.with_suffix(".luauc").write_bytes(b"old")
        self.generate()
        self.assertFalse(script.with_suffix(".luauc").exists())
        self.assertFalse(script.exists())

    def test_bad_compiler_cannot_publish(self):
        # No script remains in this release. Force the original recipes through
        # the same publishing path to keep the bad-compiler gate meaningful.
        sys.path.insert(0, str(TOOLS))
        self.addCleanup(sys.path.remove, str(TOOLS))
        import portgen
        argv = [*map(str, self.cli[1:]), "--luau-compile", "/usr/bin/true"]
        with patch.dict(portgen.definition.pack.OWNERS, clear=True), patch.object(sys, "argv", argv), \
                patch("argparse.ArgumentParser.error", side_effect=ValueError) as error:
            with self.assertRaises(ValueError):
                portgen.main()
            self.assertIn("invalid Luau bytecode", error.call_args.args[0])
        self.assertFalse(self.folder.exists())

    def test_per_row_contract_rejects_missing_script_and_wrong_menu_index(self):
        self.generate()
        portgen = self.load_portgen()
        definition = portgen.definition
        ref = load(REF)
        pages = definition.mdsl.classify(ref)["pages"]
        dest, _ = self.without_owners()
        with patch.dict(definition.pack.OWNERS, clear=True):
            previous = definition.mdsl.classify(ref)["pages"]
            source = dest / "scripts/fix.luau"
            source.unlink()
            with self.assertRaises(FileNotFoundError):
                definition.verify(dest, ref, previous)
            source.write_text("return function() return true end\n")
            with self.assertRaisesRegex(ValueError, "script drift"):
                definition.verify(dest, ref, previous)
        row = self.rows["Jason", "Ready outfits"]
        row["action"]["index"] += 1
        rows = list(self.rows.values())
        (self.folder / "definition.json").write_text(json.dumps(dict(schema=1, version=ref["version"], rows=rows)))
        (self.folder / "cases.json").write_text(json.dumps([definition.case(r) for r in rows]))
        with self.assertRaisesRegex(ValueError, "dispatch"):
            definition.verify(self.folder, ref, pages)

    def test_partial_evidence_stays_a_disabled_explanation(self):
        self.generate()
        for p, detail in [(("Hunger & thirst", "Show bars"), "HUD"),
                          (("Bodyguard Menu", "Delete this guard"), "roster"),
                          (("Weapon Menu", "Give as pickup"), "selected weapon"),
                          (("Possess, clone, forcefield", "Clone yourself"), "clone creation ABI")]:
            with self.subTest(pair=p):
                action = self.rows[p]["action"]
                self.assertFalse(action["enabled"])
                self.assertIn(detail, action["reason"])
        self.assertEqual(self.rows["Radio Menu", "Volume (%)"]["config"], "radioVolume")
        self.assertEqual(self.rows["Hunger & thirst", "Show bars"]["action"]["requires"], "toggle")
        report = load(self.folder / "coverage.json")
        self.assertEqual(report["kinds"], {"mdsl": 824, "menu_dispatch": 13,
                                           "final-unresolved": 93, "unresolved": 0})
        self.assertEqual(report["final-unresolved"], {"blocked": 39, "needs_binding": 25,
                                                      "new_action_type": 13, "parameterized": 16})
        self.assertEqual(report["unresolved"], {})
        for row in self.rows.values():
            if row["kind"] == "final-unresolved":
                self.assertIs(row["action"]["enabled"], False)
                self.assertEqual(row["action"]["op"], row["kind"])
                self.assertTrue(row["action"]["reason"].strip())
                self.assertNotIn("verify source/consumer", row["action"]["reason"])

    def test_existing_operation_is_reusable_not_a_label_lookup(self):
        sys.path.insert(0, str(TOOLS))
        self.addCleanup(sys.path.remove, str(TOOLS))
        import recipes
        # Input to the recipe stage after the exact pair has a unique C match.
        route = dict(mode="auto", type=0, action=22, arg=100)
        task = dict(key="Another label for the same C operation", action=route)
        self.assertIsNone(recipes.emit(self.out, task, "kPostFx"))
        task["action"]["mode"] = "blocked"
        self.assertIsNone(recipes.emit(self.out, task, "kTime"))
        task["action"]["mode"] = "auto"
        self.assertIsNotNone(recipes.emit(self.out, task, "kTime"))
