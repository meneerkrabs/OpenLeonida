import csv
import hashlib
import json
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
CLI = ROOT / "tools/portgen/portgen.py"
OLD = ROOT / "tests/portgen/fixtures/v0.6/rows.json"


def load(path):
    return json.loads(path.read_bytes())


class PortgenTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.data = self.root / "data"
        self.out = self.root / "out"
        self.tag = "v0.7.1"
        self.folder = self.out / self.tag

    def cli(self, *args, success=True):
        proc = subprocess.run([sys.executable, CLI, "--version", self.tag,
                               "--out", self.out, *args], text=True, capture_output=True)
        self.assertEqual(proc.returncode == 0, success, proc.stderr + proc.stdout)
        return proc

    def test_release_delta_and_candidate(self):
        self.cli("--previous", "v0.6")
        delta = load(self.folder / "delta.json")
        self.assertEqual(delta["previous"], "v0.6")
        self.assertEqual(load(OLD)["key_count"], 2647)
        for category, expected in [("pages", [12, 13, 0]), ("rows", [63, 0, 4]),
                                   ("labels", [1672, 28, 79])]:
            fields = ("added", "changed", "removed")
            self.assertEqual([len(delta[category][k]) for k in fields], expected)
        self.assertIn("Give all weapons: ", delta["labels"]["removed"])
        self.assertIn("Hunger & thirst", delta["pages"]["added"])
        original = ROOT / "data/parity" / self.tag
        self.assertEqual((self.folder / "rows.json").read_bytes(), (original / "rows.json").read_bytes())
        candidate = load(self.folder / "baseline.json")
        for page, keys in load(original / "baseline.json")["implemented"].items():
            self.assertLessEqual(set(keys), set(candidate["implemented"][page]))
        summary = (self.folder / "summary.md").read_text()
        self.assertIn("1672", summary)
        self.assertIn("63 row tasks", summary)
        self.assertIn("189 ported, 79 blocked, 0 open, 1 retired", summary)
        worklist = load(self.folder / "v06_worklist.json")
        self.assertEqual(worklist["total"], 269)
        self.assertEqual(sum(worklist["blockers"].values()), worklist["blocked"])
        self.assertEqual(worklist["blockers"], {
            "native_missing": 0, "handler_missing": 26, "behavior_unknown": 27,
            "ui_model_search": 1, "pose_data": 0, "other": 25,
        })
        pages = load(ROOT / "tools/parity/pages.json")
        with (ROOT / "tests/data/v06_rows.csv").open(encoding="utf-8", newline="") as stream:
            items = [r for r in csv.DictReader(stream) if r["ref"] == "128"]
        self.assertEqual(len(items), 76)
        for row in items:
            wired = candidate["implemented"][pages[row["table"]]]
            self.assertEqual(row["label"] in wired, row["status"] == "ported", row["label"])
        self.assertIn("1642 text reviews", summary)
        self.assertIn("Give all weapons: ", (self.folder / "delta.md").read_text())

    def fixture(self):
        self.tag = "v0.10.0"
        self.folder = self.out / self.tag
        self.archive = self.root / "LeonidaMenu_v0.10.0.zip"
        self.label = ' 🐚 "quote" \\ | <img> `  '
        for version in ("v0.8.0", "v0.9.0"):
            folder = self.data / version
            folder.mkdir(parents=True)
            before = dict(schema=1, version=version, key_count=3, unplaced=["Move"], rows=[
                dict(page="Main Menu", key="Self Menu", source="CONFIG.md", config="old"),
                dict(page="Lost", key="Old", source="reviewed hint")])
            (folder / "rows.json").write_text(json.dumps(before))
        self.pack()
        return [self.archive, "--data-dir", self.data]

    def pack(self, raw=None):
        language = {"_note": "skip", "Self Menu": "ignored", self.label: "", "Move": "", " part ": ""}
        with zipfile.ZipFile(self.archive, "w") as z:
            z.writestr("language.json", raw or json.dumps(language))
            z.writestr("CONFIG.md", "| `new` | Main Menu: Self Menu |\n"
                       f"| `example` | New: {self.label} |\n"
                       "| `moved` | New: Move |\n| `second` | Other: Move |\n")
            z.writestr("../other", "do not extract")

    def test_zip_follow_up_and_red_scaffolds(self):
        args = self.fixture()
        self.cli(*args, "--scaffold")
        delta = load(self.folder / "delta.json")
        self.assertEqual(delta["previous"], "v0.9.0")
        self.assertEqual(delta["pages"]["removed"], ["Lost"])
        self.assertIn("Move", delta["labels"]["changed"])
        self.assertEqual(delta["rows"]["changed"][0]["before"]["config"], "old")
        todo = load(self.folder / "todo.json")
        items = todo["items"]
        self.assertEqual(len(items), 4)
        self.assertIn(self.label, [t["key"] for t in items])
        self.assertEqual([r["key"] for r in todo["text_reviews"]], [" part "])
        self.assertEqual({r["page"] for r in todo["page_reviews"]}, {"New", "Other", "Main Menu"})
        self.assertEqual(len({t["test_name"] for t in items}), len(items))
        md = (self.folder / "todo.md").read_text()
        self.assertNotIn("<img>", md)
        for task in items:
            self.assertTrue(task["owner_module"] and task["acceptance"])
            self.assertIn(task["test_name"], md)
        tests = self.folder / "scaffolds/test_delta.py"
        red = subprocess.run([sys.executable, tests], capture_output=True, text=True)
        self.assertEqual(red.returncode, 1, red.stderr)
        self.assertIn("FAILED (failures=4)", red.stderr)
        self.assertFalse((self.root / "other").exists())
        self.assertFalse((self.data / self.tag).exists())

    def baseline(self, folder, keys):
        digest = hashlib.sha256((folder / "rows.json").read_bytes()).hexdigest()
        base = dict(schema=1, version=folder.name, rows_sha256=digest, implemented=keys)
        (folder / "baseline.json").write_text(json.dumps(base))

    def test_apply_new_then_refuse_tradeoff_or_drift(self):
        args = self.fixture()
        dest = self.data / self.tag
        self.cli(*args, "--apply")
        self.assertEqual(load(dest / "baseline.json")["implemented"], {"Main Menu": ["Self Menu"]})
        self.cli("--data-dir", self.data, "--apply")
        self.baseline(dest, {"New": ["Move"]})  # one lost, one gained; never net the two
        before = {p: p.read_bytes() for p in dest.iterdir()}
        err = self.cli(*args, "--apply", success=False)
        self.assertIn("lost", err.stderr)
        self.pack('{"Self Menu":""}')
        self.assertIn("drift", self.cli(*args, "--apply", success=False).stderr)
        self.assertEqual(before, {p: p.read_bytes() for p in dest.iterdir()})

    def test_previous_pin_cannot_be_ignored(self):
        args = self.fixture()
        old = self.data / "v0.9.0"
        self.baseline(old, {"Lost": ["Old"]})
        self.assertIn("lost", self.cli(*args, "--apply", success=False).stderr)
        self.assertFalse((self.data / self.tag).exists())

    def test_bad_inputs_never_publish(self):
        args = self.fixture()
        for extra in (["--previous", "v0.10.0"], ["--version", "../bad"],
                      ["--version", "v0.10.1"], ["--previous", "v9.9.9"], ["--out", self.data]):
            with self.subTest(extra=extra):
                self.cli(*args, *extra, success=False)
        for raw in ('{"Self Menu":"", "Self Menu":"again"}', '{"Self Menu":"", "\\u0000":""}',
                    '{"Self Menu":{"nested":""}}', '{}'):
            self.pack(raw)
            self.cli(*args, success=False)
        self.pack()
        old = self.data / "v0.9.0/rows.json"
        for changes in (dict(schema=9), dict(key_count=1), dict(version="v0.8.0"),
                        dict(unplaced=["Old"]), dict(rows=[])):
            raw = old.read_bytes()
            old.write_text(json.dumps({**json.loads(raw), **changes}))
            self.cli(*args, success=False)
            old.write_bytes(raw)
        self.assertFalse((self.data / self.tag).exists())
        self.assertFalse(self.folder.exists())

    def test_plan_without_wiring_does_not_create_empty_pin(self):
        args = self.fixture()
        self.pack('{"Move":""}')
        self.cli(*args)
        self.assertTrue(load(self.folder / "todo.json")["items"])
        self.assertFalse((self.folder / "baseline.json").exists())
        self.cli(*args, "--apply", success=False)
        self.assertFalse((self.data / self.tag).exists())

    @unittest.skipUnless(shutil.which("rustc"), "rustc not installed")
    def test_rust_exact_bytes_empty_delta_and_corruption(self):
        args = self.fixture()
        self.cli(*args, "--emit", "rust")
        rust = self.folder / "rust"
        src = rust / "menu_rows.rs"
        check = [sys.executable, rust / "test_rows.py"]
        self.assertIn("#![no_std]", src.read_text())
        good = subprocess.run(check, text=True, capture_output=True)
        self.assertEqual(good.returncode, 0, good.stderr)
        self.assertIn("4 rows", good.stdout)
        source = self.folder / "rows.json"
        raw = source.read_bytes()
        source.write_text(raw.decode().replace('"Move"', '"Moved"'))
        bad = subprocess.run(check, text=True, capture_output=True)
        self.assertNotEqual(bad.returncode, 0)
        self.assertIn("reference", bad.stderr)
        previous = self.root / "copy.json"
        previous.write_text(raw.decode().replace(self.tag, "v0.9.9"))
        self.cli(*args, "--previous", previous, "--emit", "rust")
        same = subprocess.run(check, text=True, capture_output=True)
        self.assertEqual(same.returncode, 0, same.stderr)
        self.assertIn("0 rows", same.stdout)
        self.cli(*args)
        self.assertFalse(src.exists())

    def test_apply_ratchets_and_rechecks_data(self):
        args = self.fixture()
        self.pack('{"Self Menu":"", "Player Model Menu":""}')
        self.cli(*args, "--apply")
        target = self.data / self.tag
        self.baseline(target, {"Main Menu": ["Self Menu"]})
        self.cli("--data-dir", self.data)
        self.assertEqual(load(target / "baseline.json")["implemented"], {"Main Menu": ["Self Menu"]})
        self.cli("--data-dir", self.data, "--apply")
        pin = load(target / "baseline.json")
        self.assertTrue({"Self Menu", "Player Model Menu"} <= set(pin["implemented"]["Main Menu"]))
        self.assertEqual(pin["rows_sha256"], hashlib.sha256((target / "rows.json").read_bytes()).hexdigest())
        rows = target / "rows.json"
        rows.write_bytes(rows.read_bytes() + b"\n")
        self.assertIn("drift", self.cli("--data-dir", self.data, "--apply", success=False).stderr)
        self.assertEqual(load(target / "baseline.json"), pin)

    def dispatch(self):
        binary = self.root / "dispatch"
        subprocess.run([os.getenv("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", ROOT / "LeonidaMenu/src",
                        self.folder / "test_dispatch.c", "-o", binary], check=True)
        subprocess.run([binary], check=True)
        items = load(self.folder / "todo.json")["items"]
        return {(t["page"], t["key"]): t["action"] for t in items}

    def test_release_handler_routes_scoped_and_guarded(self):
        self.cli("--previous", "v0.6", "--emit", "rust")
        actions = self.dispatch()
        for page, action in [("Saved locations", 203), ("Model favorites (XML)", 209),
                             ("Saved cars (XML files)", 211), ("Saved outfits (XML)", 211)]:
            desc = actions[page, "Reload folder"]
            self.assertEqual((desc["mode"], desc["handler"], desc["action"]), ("auto", "run_action", action))
        self.assertEqual(actions["Saved locations", "Save current position"]["action"], 206)
        self.assertEqual(actions["Saved locations", "Cross on a location"]["action"], 202)
        self.assertEqual(actions["Saved cars (XML files)", "Cross on a car"]["argument"], "selected_row")
        self.assertEqual(actions["World Menu", "Chaos & Zombies"]["target"], 61)
        self.assertEqual(actions["ViceOnline Menu", "Send message"]["arg"], 106)
        self.assertEqual(actions["Mission Replay", "Chapter 1"]["mode"], "blocked")
        self.assertNotEqual(actions["Spooner maps", "Reload folder"]["mode"], "auto")
        self.assertEqual(actions["Hunger & thirst", "Show bars"]["handler"], "change")
        self.assertEqual(actions["Settings", "Saved settings"]["mode"], "display")
        self.assertEqual(actions["Settings", "Language file"]["type"], 2)
        self.assertEqual(actions["Self Menu", "Hunger & thirst"]["mode"], "parameterized")
        self.assertEqual(actions["Radio Menu", "Station in every car"]["source"], 118)
        pickup = actions["Weapon Menu", "Give as pickup"]
        self.assertEqual(pickup["mode"], "new_action_type")
        self.assertIn("MenuItem", pickup["signature"])
        self.assertEqual(len(actions), 63)

    @unittest.skipUnless(shutil.which("rustc"), "rustc not installed")
    def test_rust_release_dispatches(self):
        self.cli("--previous", "v0.6", "--emit", "rust")
        items = load(self.folder / "todo.json")["items"]
        probe = subprocess.run([sys.executable, self.folder / "rust/test_rows.py"],
                               check=True, text=True, capture_output=True)
        routed = sum(1 for item in items if item["action"]["mode"] == "auto")
        self.assertIn(f"{routed} dispatches", probe.stdout)

    def test_routing_is_not_based_on_similar_words(self):
        args = self.fixture()
        self.cli(*args)
        src = self.folder / "rows.json"
        data = load(src)
        pairs = [("Teleport Menu", "Teleport to waypoint"), ("Teleport Menu", "Auto teleport to waypoint"),
                 ("Teleport Menu", "Save current position"), ("Elsewhere", "Teleport to waypoint"),
                 ("Settings", "Menu scale (%)"), ("Settings", "Anchor"), ("New", self.label),
                 ("Stats Menu", "Set unknown stat"), ("Elsewhere", "Call native 321"),
                 ("New", "Spawn unknown model")]
        data.update(rows=[dict(page=p, key=k, source="reviewed hint") for p, k in pairs],
                    unplaced=[], key_count=len({k for p, k in pairs}))
        d = self.data / self.tag
        d.mkdir()
        (d / "rows.json").write_text(json.dumps(data))
        self.cli("--data-dir", self.data)
        actions = self.dispatch()
        self.assertEqual(actions[pairs[0]]["action"], 11)
        self.assertEqual(actions[pairs[2]]["action"], 6)
        for idx, kind in [(1, 2), (4, 3), (5, 4)]:
            desc = actions[pairs[idx]]
            self.assertEqual((desc["mode"], desc["type"], desc["handler"]), ("auto", kind, "change"))
        for i in [3, 6, 7, 8, 9]:
            self.assertNotEqual(actions[pairs[i]]["mode"], "auto")
        for idx, family in [(7, "stat"), (8, "native-call"), (9, "spawn")]:
            self.assertEqual(actions[pairs[idx]]["family"], family)
