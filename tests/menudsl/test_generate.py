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
        for pair in [("Weather Menu", "Clouds"), ("Stats Menu", "Max health"),
                     ("Weapon Menu", "Give weapon"), ("Hotkeys", "Teleport to waypoint")]:
            self.assertEqual(self.rows[pair]["action"]["op"], "needs_new_action", pair)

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
            self.assertEqual(self.rows["Spooner maps", key]["action"], generate.action("needs_new_action"))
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
        promoted = (set(pack.OWNERS) - additions) | {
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

    def test_owner_actions(self):
        pair = ("Effects Menu", "Reset defaults")
        self.assertEqual(self.rows[pair]["action"], generate.action("owner_action"))
        self.assertEqual(self.rows["Vehicle Menu", "Repair vehicle"]["action"],
                         generate.action("owner_action"))
        self.assertEqual(self.rows["Mission Replay", "Restore"]["action"],
                         generate.action("needs_new_action"))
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
        self.assertEqual(self.rows["Outfit slot", "Ready outfits"]["action"],
                         generate.action("needs_new_action"))  # static-parent guard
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

    def test_cli_repack(self):
        with tempfile.TemporaryDirectory() as td:
            out = Path(td)
            cmd = [sys.executable, "-B", ROOT / "tools/menudsl/generate.py", "--out", out]
            result = subprocess.run(cmd, check=True, capture_output=True, text=True)
            self.assertIn("classified", result.stdout)
            summary = json.loads((out / "summary.json").read_text())
            self.assertEqual(summary["classified"] + summary["counts"]["needs_new_action"], 930)
            self.assertEqual(sum(summary["counts"].values()), 930)
            self.assertIn("Fun Menu", summary["unreachable"])
            self.assertNotIn("Food", summary["unreachable"])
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
