"""The parity input is a set of placed page/key pairs, not a menu tree."""
import copy
import hashlib
import json
import sqlite3
import struct
import subprocess
import tempfile
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.menudsl import generate, pack


class Generation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = json.loads((ROOT / "data/parity/v0.7.1/rows.json").read_text())
        cls.menu = generate.classify(cls.source)
        cls.rows = {(page["name"], row["key"]): row for page in cls.menu["pages"]
                    for row in page["rows"]}

    def test_pandamart_extension_is_exact_and_keeps_release_pairs(self):
        with tempfile.TemporaryDirectory() as out:
            subprocess.run([sys.executable, "-B", str(ROOT / "tools/menudsl/generate.py"),
                            "--pandamart", "--out", out], check=True, stdout=subprocess.PIPE)
            menu = json.loads((Path(out) / "menu.json").read_text())
            self.assertEqual((Path(out) / "menu.bin").read_bytes(), pack.encode(menu))
            rows = next(p["rows"] for p in menu["pages"] if p["name"] == "Lua/Luau Plugins Menu")
            self.assertEqual([(r["key"], r["when"], r["action"]) for r in rows[-2:]], [
                ("PandaMart (test)", "scripts_enabled", {"op": "run_script", "args": [0]}),
                ("PandaMart status", "always", {"op": "owner_status", "args": []})])
            rows[-2]["action"]["args"][0] = 3
            with self.assertRaises(ValueError):
                pack.encode(menu)
            del rows[-2:]
            self.assertEqual(menu, self.menu)

    def test_embedded_is_release_binary(self):
        with tempfile.TemporaryDirectory() as out:
            path = Path(out) / "mdsl_embedded.h"
            subprocess.run([sys.executable, "-B", str(ROOT / "tools/menudsl/generate.py"),
                            "--out", out, "--embed", str(path)], check=True, stdout=subprocess.PIPE)
            self.assertEqual(bytes.fromhex(path.read_text().replace("0x", "").replace(",", " ")),
                             pack.encode(self.menu))

    def test_exact_placed_pairs_only(self):
        self.assertEqual(self.menu["pages"][0]["name"], "Main Menu")
        self.assertEqual(set(self.rows), {(r["page"], r["key"]) for r in self.source["rows"]})
        self.assertEqual(len(self.rows), 930)
        self.assertEqual(len(self.menu["pages"]), 101)
        self.assertEqual(self.rows["Self Menu", "God mode"]["config"], "godMode")
        self.assertEqual(self.rows["Vehicle Menu", "God mode"]["config"], "vehicleGodMode")
        self.assertEqual(self.rows["Self Menu", "God mode"]["action"], {"op": "toggle", "args": []})
        self.assertEqual(self.rows["Hotkeys", "Teleport to waypoint"]["action"]["op"], "disabled")

    def test_reviewed_non_actions(self):
        # Independent inventory: a missing/renamed row cannot become a fresh
        # link or a write, nor can a new ambiguous row inherit this review.
        expected = {
            ("Weather Menu", "Clouds"): "preset",
            ("Paint", "Body trim (gold, carbon)"): "trim",
            ("Paint", "Wraps & liveries (gold)"): "wrap",
            ("Ped god mode", "Pick nearby peds"): "empty",
            ("Outfit slot", "Ready outfits"): "parent",
            ("Jason", "Ready outfits"): "player",
            ("Lucia", "Ready outfits"): "player",
        }
        for key in ["Criminal profile", "Max all", "Max focus", "Max health",
                    "Max melee stamina", "Max stamina", "Reset profile"]:
            expected["Stats Menu", key] = "character"
        for key in ["Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4", "Chapter 5", "Other missions"]:
            expected["Mission Replay", key] = "mission list"
        for key in ["Give weapon", "All weapons & variants", "Weapon Editor (held gun)"]:
            expected["Weapon Menu", key] = "browse"
        notices = {p: r["action"] for p, r in self.rows.items()
                   if r["action"]["op"] in ("disabled", "view_only") and p not in pack.REFUSALS}
        self.assertEqual(set(notices), set(expected))
        self.assertEqual(len(notices), 23)
        controls = generate.controls()
        for pair, reason in expected.items():
            with self.subTest(pair=pair):
                item = notices[pair]
                self.assertEqual(item["op"], "view_only" if pair[0] == "Weapon Menu" else "disabled")
                self.assertEqual(item["args"], [])
                self.assertIn(reason, item["reason"].lower())
                candidates = controls[pair]
                if pair[0] in ("Stats Menu", "Weather Menu"):
                    self.assertEqual(len(candidates), 2)
                    self.assertEqual(self.rows[pair]["evidence"], "ambiguous")
                else:
                    self.assertEqual(len(candidates), 1)
                    self.assertEqual(candidates[0][1]["type"],
                                     "MENU_ITEM_BROWSE" if pair[0] == "Weapon Menu" else "1")
                # Review is sticky even if only one variant survives upstream.
                self.assertEqual(generate.describe(pair, candidates[:1], {pair[1]}, True)[0], item)
        self.assertEqual(generate.describe(("Other", "Clouds"), controls["Weather Menu", "Clouds"],
                                           {}, False)[0], generate.action("needs_new_action"))
        for op, key in [("disabled", ("Weather Menu", "Clouds")),
                        ("view_only", ("Weapon Menu", "Give weapon"))]:
            notice = notices[key]
            for change in (dict(args=[1]), dict(reason=""), dict(reason="unreviewed"),
                           dict(op="view_only" if op == "disabled" else "disabled")):
                with self.assertRaises(ValueError):
                    pack.encode(dict(schema=1, version="test", pages=[dict(name=key[0], rows=[
                        dict(key=key[1], when="always", action=dict(notice, **change))])]))

    def test_reviewed_disabled_reasons_and_open_inventory(self):
        disabled = {pair: r for pair, r in self.rows.items() if r["action"]["op"] == "disabled" and pair in pack.REFUSALS}
        self.assertEqual(len(disabled), 83)
        self.assertEqual(set(disabled), set(pack.REFUSALS))
        self.assertEqual(sum(r["evidence"] == "no table match" for r in disabled.values()), 37)
        self.assertFalse(any(row["action"]["op"] == "needs_new_action" for row in self.rows.values()))
        for pair, row in disabled.items():
            self.assertTrue(row["action"]["reason"].strip(), pair)
            self.assertFalse(row["action"]["args"])
        for change in ({"args": [1]}, {"reason": " "}, {"reason": None}, {"hash": pack.CLOCK}):
            with self.assertRaises(ValueError):
                pack.operands(dict(op="disabled", args=[], reason="no owner") | change, "always", {}, {})
        # A reviewed disposition cannot swallow an unreviewed new release row.
        changed = dict(self.source, rows=[dict(page="Radio Menu", key="New volume")])
        self.assertEqual(generate.classify(changed)["pages"][0]["rows"][0]["action"],
                         generate.action("needs_new_action"))

    def test_refusals_do_not_cross_releases_or_grant_authority_on_drift(self):
        pair = ("Weapon Menu", "Give as pickup")
        sample = dict(self.source, rows=[dict(page=pair[0], key=pair[1])])
        future = generate.classify(dict(sample, version="v999"))
        self.assertEqual(future["pages"][0]["rows"][0]["action"], generate.action("needs_new_action"))
        from unittest.mock import patch
        with patch.object(generate, "controls", return_value={pair: [("unexpected", {"type": "2"})]}):
            with self.assertRaisesRegex(ValueError, "reviewed refusal drift"):
                generate.classify(sample)

    def test_scoped_actions(self):
        expected = {
            ("Main Menu", "World Menu"): ("submenu", ["World Menu"]),
            ("Self Menu", "Hunger & thirst"): ("submenu", ["Hunger & thirst"]),
            ("World Menu", "Chaos & Zombies"): ("submenu", ["Chaos & zombies"]),
            ("World Menu", "Clear area"): ("submenu", ["Clear area"]),
            ("World Menu", "Sky & Physics"): ("submenu", ["World & sky"]),
            ("Garage Menu", "Old garage slots"): ("submenu", ["Garage slot"]),
            ("World Menu", "Blackout"): ("choice", []),
            ("Misc Menu", "Mission Replay"): ("submenu", ["Mission Replay"]),
            ("View & Camera", "Post Effects Camera Menu"): ("submenu", ["Post Effects Camera Menu"]),
            ("Screen Effects", "No dark edges"): ("toggle", []),
            ("XML Community Menu", "Teleport Menu"): ("submenu", ["Saved locations"]),
            ("Teleport Menu", "Teleport to waypoint"): ("teleport", [0]),
            ("Food", "Apple"): ("spawn", [17]),
            ("Stats Menu", "Relationship points"): ("set_stat", [0]),
            ("Bodyguard Menu", "Give weapon to guards"): ("give_weapon", [1]),
            ("Weather Menu", "Rain"): ("weather", [9]),
            ("IPL Menu", "Street Trash III"): ("interior", [0, 0]),
            ("Notification Menu", "Toast"): ("notify", [4]),
            ("Lua/Luau Plugins Menu", "Start script"): ("run_script", [0]),
        }
        for pair, (op, args) in expected.items():
            self.assertEqual(self.rows[pair]["action"], {"op": op, "args": args}, pair)
        self.assertEqual(self.rows["Lua/Luau Plugins Menu", "Start script"]["when"], "scripts_enabled")
        self.assertGreater(sum(r["action"]["op"] != "needs_new_action" for r in self.rows.values()),
                           len(self.rows) / 2)

    def test_browser_and_status_anchors(self):
        for page, key in [("Saved locations", "Cross on a location"),
                          ("Saved cars (XML files)", "Cross on a car"),
                          ("Saved outfits (XML)", "Cross on an outfit"),
                          ("Model favorites (XML)", "Cross on a list")]:
            self.assertEqual(self.rows[page, key]["action"], generate.action("owner_browser"))
            self.assertEqual(self.rows[page, "Reload folder"]["action"], generate.action("owner_action"))
        self.assertEqual(self.rows["Saved locations", "Save current position"]["action"],
                         generate.action("owner_action"))
        self.assertEqual(self.rows["Settings", "Saved settings"]["action"], generate.action("owner_status"))
        for key in ["Cross on a map", "Reload folder"]:
            self.assertEqual(self.rows["Spooner maps", key]["action"]["op"], "disabled")
        for op in ("owner_browser", "owner_status"):
            with self.assertRaises(ValueError):
                pack.operands(generate.action(op, 0), "always", {}, {})
            with self.assertRaisesRegex(ValueError, "unapproved owner"):
                pack.encode(dict(schema=1, version="test", pages=[dict(name="Saved locations", rows=[
                    dict(key="Reload folder", when="always", action=generate.action(op))])]))

    def test_previous_wire_image_except_promotions(self):
        # Downgrading just the reviewed promotions must reproduce the complete
        # old file: IDs, operands, predicates, config, labels and order included.
        previous = copy.deepcopy(self.menu)
        # Exact promotions after #18 (including display-only placeholders).
        reviewed = {
            ("Animations Menu", "Ambient &amp; scenarios (3319)"): "owner_status",
            ("Animations Menu", "Animals (4276)"): "owner_status",
            ("Animations Menu", "Combat (9311)"): "owner_status",
            ("Animations Menu", "Cutscenes &amp; missions (7220)"): "owner_status",
            ("Animations Menu", "Dances (1362)"): "owner_status",
            ("Animations Menu", "Facial (182)"): "owner_status",
            ("Animations Menu", "Gestures &amp; reactions (7972)"): "owner_status",
            ("Animations Menu", "Movement (6925)"): "owner_status",
            ("Animations Menu", "Other (5661)"): "owner_status",
            ("Animations Menu", "Paired (ready)"): "owner_status",
            ("Animations Menu", "Phone &amp; selfies (2018)"): "owner_status",
            ("Animations Menu", "Playing now"): "owner_status",
            ("Animations Menu", "Sitting &amp; lying (5127)"): "owner_status",
            ("Animations Menu", "Smoking &amp; drinking (4393)"): "owner_status",
            ("Animations Menu", "Vehicles (12065)"): "owner_status",
            ("Animations Menu", "Workout (288)"): "owner_status",
            ("Bodyguard Menu", "Consumables (guards use them)"): "owner_status",
            ("Bodyguard Menu", "Outfit Changer (dress guards)"): "owner_status",
            ("Bodyguard Menu", "Outfits per bodyguard"): "owner_status",
            ("Bodyguard Menu", "Weapon Editor (guards' guns)"): "owner_status",
            ("Other peds", "Dismiss chauffeur"): "owner_action",
            ("Player actions", "Tennis swing (+racket, saved)"): "owner_action",
            ("Possess, clone, forcefield", "Possess nearest ped"): "owner_action",
            ("Possess, clone, forcefield", "Return to my character"): "owner_action",
            ("Remove Entities", "Delete everything spawned"): "owner_action",
            ("Remove Entities", "Delete spawned animals"): "owner_action",
            ("Spawn and attackers", "Passengers in my car"): "owner_action",
            ("Spawn and attackers", "Sentry here"): "owner_action",
            ("VI-Patches Menu", "No Dark Edges"): "toggle",
            ("VI-Patches Menu", "No Vignette"): "toggle",
            ("VI-Patches Menu", "No depth of field"): "toggle",
            ("VI-Patches Menu", "No lens flare"): "toggle",
            ("Vehicle / Extras", "Clone last car (model)"): "owner_action",
            ("Vehicle / Extras", "Last car: come to me"): "owner_action",
            ("Vehicle Menu", "Fix engine"): "owner_action",
            ("Vehicle convoy", "Spawn convoy car (vehicle list)"): "owner_status",
        }
        for page in previous["pages"]:
            for row in page["rows"]:
                pair = page["name"], row["key"]
                if pair in pack.REFUSALS:
                    self.assertEqual(row["action"]["op"], "disabled")
                    row["action"] = generate.action("needs_new_action")
                if pair in reviewed:
                    self.assertEqual(row["action"], generate.action(reviewed[pair]), pair)
                    row.pop("notice", None)
                    row["action"] = generate.action("needs_new_action")
        prior = pack.encode(previous)
        self.assertEqual(hashlib.sha256(prior).hexdigest(),
                         "9f73159e13ed5544c1e4ccab68785c935fd50ff3eeab0dbba7290ed702f9b0fc")
        blob = pack.encode(self.menu)
        self.assertEqual(len(blob), len(prior))
        self.assertEqual(sum(a != b for a, b in zip(prior, blob)), 119)
        # Zero-word notices change only the 23 old opcode bytes, not even
        # operand offsets in later records. Reconstruct the full #18 binary.
        for page in previous["pages"]:
            for row in page["rows"]:
                if row["action"]["op"] in ("disabled", "view_only"):
                    row["action"] = generate.action("needs_new_action")
        old = pack.encode(previous)
        self.assertEqual(hashlib.sha256(old).hexdigest(),
                         "533d4386e183618f81c8a2fff95f6dad3e280e5e182cdf75aeaab897b797c27e")
        blob = prior
        self.assertEqual(len(blob), len(old))
        self.assertEqual(sum(a != b for a, b in zip(old, blob)), 23)
        # Exact additions since #16. Read the independent list from the test,
        # not from a guessed opcode range or a prefix of the production table.
        additions = {
            ("Alien & UFO", "Back to my character"),
            ("Alien & UFO", "Ufo Abduction Cattle"),
            ("Animations Menu", "Type animation (dict clip)"),
            ("Bodyguard Menu", "Type weapon name for guards"),
            ("Chaos & zombies", "Lightning strike (aim)"),
            ("Garage slot", "Clear this slot"),
            ("Garage slot", "Spawn saved car"),
            ("Insanity", "Launch everything into the sky"),
            ("Movement & height", "Reveal map (fog of war)"),
            ("Outfit presets", "Clear this slot"),
            ("Player Model Menu", "Back to my character"),
            ("Player Model Menu", "Type model name"),
            ("Player actions", "Become nearest animal"),
            ("Preview", "Action (plays a sound)"),
            ("Preview", "Reset preview values"),
            ("Self Menu", "Full heal"),
            ("Spawn and attackers", "Spawn attackers"),
            ("Stance & wheels", "Reset to stock"),
            ("Vehicle convoy", "Add my car (I take another)"),
            ("Vehicle convoy", "Add nearest empty car"),
            ("Vehicle convoy", "Remove convoy cars"),
            ("ViceOnline Menu", "Leave session"),
            ("ViceOnline Menu", "Send message"),
            ("Weapon Menu", "Max ammo"),
            ("Weapon Menu", "Refill clip"),
            ("Weapon Menu", "Type weapon name"),
            ("Paint", "Paint types (pearl, flake)"),
            ("Paint", "Respray colours (by name)"),
            ("Saved locations", "Cross on a location"),
            ("Saved locations", "Reload folder"),
            ("Saved locations", "Save current position"),
            ("Model favorites (XML)", "Cross on a list"),
            ("Model favorites (XML)", "Reload folder"),
            ("Saved cars (XML files)", "Cross on a car"),
            ("Saved cars (XML files)", "Reload folder"),
            ("Saved outfits (XML)", "Cross on an outfit"),
            ("Saved outfits (XML)", "Reload folder"),
            ("Settings", "Saved settings"),
        }
        for page in previous["pages"]:
            for row in page["rows"]:
                pair = page["name"], row["key"]
                if pair in additions:
                    self.assertNotEqual(row["action"]["op"], "needs_new_action", pair)
                    self.assertEqual(row["action"], generate.action(pack.OWNERS[pair][0]))
                    row["action"] = generate.action("needs_new_action")
        self.assertEqual(hashlib.sha256(pack.encode(previous)).hexdigest(),
                         "e1a52330a979d748c441180053d358d0fdc7d3adf7138a2ca4d3ad74985913ee")
        promoted = (set(pack.OWNERS) - additions - reviewed.keys()) | {
            ("World Menu", "Sky & Physics"), ("Garage Menu", "Old garage slots")}
        self.assertEqual(len(promoted), 94)
        for page in previous["pages"]:
            for row in page["rows"]:
                pair = page["name"], row["key"]
                if pair in promoted:
                    self.assertEqual(row["action"]["op"], pack.OWNERS.get(pair, ("submenu",))[0])
                    row["action"] = generate.action("needs_new_action")
                    promoted.remove(pair)
        self.assertFalse(promoted)
        self.assertEqual(hashlib.sha256(pack.encode(previous)).hexdigest(),
                         "d79f215c48acafb1310992b23d1cc9688e830741e030f0125935c29ffe0bad8a")

    def test_reviewed_sources_fail_closed(self):
        controls = generate.controls()
        for pair in [("Animations Menu", "Animals (4276)"), ("VI-Patches Menu", "No Vignette")]:
            table, fields = controls[pair][0]
            for change in ({"arg": "9"}, {"action": "7"}, {"page": "1"}, {"type": "0"}):
                self.assertEqual(generate.describe(pair, [(table, dict(fields, **change))], {}, False)[0],
                                 generate.action("needs_new_action"))
            self.assertEqual(generate.describe(pair, controls[pair] * 2, {}, False)[0],
                             generate.action("needs_new_action"))
        pair = ("Animations Menu", "Animals (4276)")
        table, fields = controls[pair][0]
        self.assertEqual(generate.describe(pair, [(table, dict(fields, text='"changed"'))], {}, False)[0],
                         generate.action("needs_new_action"))

    def test_owner_actions(self):
        pair = ("Effects Menu", "Reset defaults")
        self.assertEqual(self.rows[pair]["action"], generate.action("owner_action"))
        self.assertEqual(self.rows["Vehicle Menu", "Repair vehicle"]["action"],
                         generate.action("owner_action"))
        self.assertEqual(self.rows["Mission Replay", "Restore"]["action"]["op"], "disabled")
        for table, code in [("kCameraGrading", "59"), ("kCameraView", "69")]:
            altered = [(table, {"type": "0", "action": code})]
            self.assertEqual(generate.describe(pair, altered, {}, False)[0],
                             generate.action("needs_new_action"))
        with self.assertRaises(ValueError):
            pack.operands(generate.action("owner_action", 69), "always", {}, {})

    def test_owner_cannot_fall_back_to_widget_or_inferred_link(self):
        pair = ("Paint", "Respray colours (by name)")
        controls = generate.controls()
        source = controls[pair]
        for matches in ([], source * 2, [("kVehsubPaint", {"type": "4"})]):
            with self.subTest(matches=matches):
                self.assertEqual(generate.describe(pair, matches, {pair[1]}, True)[0],
                                 generate.action("needs_new_action"))
        for pair in [("Saved locations", "Cross on a location"), ("Garage slot", "Clear this slot")]:
            table, fields = controls[pair][0]
            for change in ({"arg": "2"}, {"action": "202"}, {"page": "1"}):
                self.assertEqual(generate.describe(pair, [(table, dict(fields, **change))], {}, False)[0],
                                 generate.action("needs_new_action"))

    def test_owner_links(self):
        pair = ("Teleport Menu", "Nightclubs")
        self.assertEqual(self.rows[pair]["action"], generate.action("owner_link"))
        self.assertEqual(self.rows["Vehicle Menu", "Handling"]["action"], generate.action("owner_link"))
        self.assertEqual(self.rows["Outfit slot", "Ready outfits"]["action"]["op"], "disabled")
        for target, arg in [("13", "0"), ("12", "1")]:
            altered = [("kTeleport", {"type": "1", "page": target, "arg": arg})]
            self.assertEqual(generate.describe(pair, altered, {}, False)[0],
                             generate.action("needs_new_action"))
        with self.assertRaises(ValueError):
            pack.operands(generate.action("owner_link", 13), "always", {}, {})
        for op in ("owner_link", "owner_action"):
            with self.assertRaisesRegex(ValueError, "unapproved owner"):
                pack.encode(dict(schema=1, version="test", pages=[dict(name="Untrusted", rows=[
                    dict(key="Nightclubs", when="always", action=generate.action(op))])]))

    def test_native_descriptors(self):
        self.assertEqual(self.rows["Time Menu", "Sunset 19:00"]["action"],
                         dict(op="native_call", hash="0x04D21127C5AD3A60", args=[19, 0, 0, 0]))
        self.assertEqual(self.rows["Weather Menu", "Natural weather"]["action"],
                         dict(op="native_call", hash="0xECE1B51627A201A3", args=[]))
        self.assertNotEqual(self.rows["Time Menu", "+1 hour"]["action"]["op"], "native_call")

    def test_roundtrip_to_wire_header(self):
        blob = pack.encode(self.menu)
        magic, version, pages, rows, _, size = struct.unpack_from("<4sHHHHI", blob)
        self.assertEqual((magic, version, pages, rows, size), (b"MDSL", 1, 101, 930, len(blob)))
        self.assertLessEqual(size, 65536)
        self.assertEqual(blob, pack.encode(json.loads(json.dumps(self.menu))))

    def test_offline_native_index(self):
        # Single-purpose unit fixture. The real DB is optional, never uploaded.
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "index.db"
            db = sqlite3.connect(path)
            db.execute("create table natives(hash, ns, name, nparams)")
            db.executemany("insert into natives values(?,?,?,?)", [
                ("0x04d21127c5ad3a60", "CLOCK", "SET_CLOCK_TIME", 4),
                ("0xece1b51627a201a3", "MISC", "CLEAR_WEATHER_TYPE_PERSIST", 0)])
            db.commit()
            self.assertEqual(pack.encode(self.menu, path), pack.encode(self.menu))
            db.execute("update natives set nparams=1 where ns='CLOCK'")
            db.commit()
            db.close()
            with self.assertRaisesRegex(ValueError, "SET_CLOCK_TIME"):
                pack.encode(self.menu, path)

    def test_supplemental_navigation(self):
        # These links exist in the source UI, but are not parity rows.
        expected = {
            ("Main Menu", "Fun Menu"): ("kMain", "60"),
            ("Fun Menu", "Insanity"): ("kFunRoot", "63"),
            ("Fun Menu", "Nearby peds & vehicles"): ("kFunRoot", "62"),
            ("Settings", "Hotkeys"): ("kSettingsHotkeysLinks", "OL_SETTINGS_HOTKEYS_PAGE"),
            ("Settings", "Layout"): ("kSettingsHotkeysLinks", "OL_SETTINGS_LAYOUT_PAGE"),
            ("Misc Menu", "ViceOnline Menu"): ("kMisc", "OL_VICEONLINE_PAGE"),
            ("Outfit presets", "Jason"): ("kPmPresets", "OL_PM_JASON_PAGE"),
            ("Outfit presets", "Lucia"): ("kPmPresets", "OL_PM_LUCIA_PAGE"),
            ("Saved outfits (XML)", "Outfit slot"): None,
        }
        pages = self.menu["pages"]
        self.assertEqual(generate.unreachable(pages), [])
        self.assertEqual(set(generate.navigation(pages)), set(expected))
        controls = generate.controls()
        for pair, source in expected.items():
            self.assertNotIn(pair, self.rows)
            if source:
                self.assertIn(source, [(t, r["page"]) for t, r in controls[pair] if r["type"] == "1"])
            else:
                items = (ROOT / "LeonidaMenu/src/items.c").read_text()
                self.assertIn('.page = XML_SLOTS_OUTFIT_PAGE, .label = "Outfit slot"', items)
        subset: list[dict] = [dict(name="Main Menu", rows=[]), dict(name="Fun Menu", rows=[])]
        self.assertEqual(generate.navigation(subset), [("Main Menu", "Fun Menu")])
        subset[0]["rows"].append(dict(key="Fun Menu", action=generate.action("toggle")))
        self.assertEqual(generate.navigation(subset), [])  # don't shadow a real row
        self.assertEqual(generate.unreachable(subset), ["Fun Menu"])
        self.assertFalse(generate.navigation(subset[:1]))

    def test_cli_repack(self):
        with tempfile.TemporaryDirectory() as td:
            out = Path(td)
            cmd = [sys.executable, "-B", ROOT / "tools/menudsl/generate.py", "--out", out]
            result = subprocess.run(cmd, check=True, capture_output=True, text=True)
            self.assertIn("classified", result.stdout)
            summary = json.loads((out / "summary.json").read_text())
            self.assertEqual((summary["classified"], summary["disabled"], summary["open"]), (930, 103, 0))
            self.assertEqual(summary["classified"] + summary["open"], 930)
            self.assertEqual(sum(summary["counts"].values()), 930)
            self.assertEqual(summary["counts"]["view_only"], 3)
            self.assertEqual(summary["unreachable"], [])
            self.assertEqual(len(summary["navigation"]), 9)
            self.assertEqual(summary["wire_unreachable"], [
                "Alien & UFO", "Fun Menu", "Hotkeys", "Insanity", "Jason", "Layout", "Lucia",
                "Nearby peds & vehicles", "Outfit slot", "ViceOnline Menu"])
            subprocess.run(cmd + ["--menu", out / "menu.json"], check=True, capture_output=True)
            self.assertEqual((out / "menu.bin").read_bytes(), pack.encode(self.menu))

    def test_schema_rejects_silently_ignored_fields(self):
        for extra in [dict(schema=True), dict(when="in_vehicle"), dict(version=None)]:
            with self.subTest(extra=extra), self.assertRaises(ValueError):
                pack.encode({**self.menu, **extra})
        bad = copy.deepcopy(self.menu)
        bad["pages"][0]["when"] = "on_foot"
        with self.assertRaises(ValueError):
            pack.encode(bad)
        with self.assertRaisesRegex(ValueError, "duplicate JSON field"):
            json.loads('{"op":"toggle", "op":"spawn"}', object_pairs_hook=generate.unique)

    def test_bad_authoring(self):
        for change in [dict(key="bad\0key"), dict(when="on_fooot"),
                       dict(action=dict(op="unknown", args=[])),
                       dict(action=dict(op="spawn", args=[76])),
                       dict(action=dict(op="run_script", args=[0])),
                       dict(action=dict(op="submenu", args=["Does not exist"])),
                       dict(action=dict(op="native_call", hash="0x04D21127C5AD3A60", args=[24, 0, 0, 0])),
                       dict(action=dict(op="native_call", hash="0x0000000000000000", args=[]))]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                bad = copy.deepcopy(self.menu)
                bad["pages"][0]["rows"][0].update(change)
                pack.encode(bad)
        bad = copy.deepcopy(self.menu)
        bad["pages"][0]["rows"].append(bad["pages"][0]["rows"][0])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            pack.encode(bad)
        with self.assertRaisesRegex(ValueError, "size"):
            pack.encode(dict(schema=1, version="test", pages=[dict(name="Page", rows=[
                dict(key=str(i) + "A" * 100, when="always", action=dict(op="toggle", args=[]))
                for i in range(600)])]))


if __name__ == "__main__":
    unittest.main()
