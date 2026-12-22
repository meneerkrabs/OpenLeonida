"""One v0.6 contract per menu row, plus regression tests for the gate itself."""
import asyncio
import csv
import os
import re
import unittest
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory

if __package__:
    from . import v06_parity as parity
else:
    import v06_parity as parity


FIXTURE = Path(__file__).parent / "data" / "v06_rows.csv"
with FIXTURE.open(encoding="utf-8", newline="") as f:
    ROWS = list(csv.DictReader(f))


class GateTests(unittest.TestCase):
    def test_report_includes_zero_counts_and_failures(self):
        report = parity.summary([dict(status="blocked", blocker="other", table="kDemo")], False)
        self.assertIn("FAIL", report)
        self.assertIn("| 0 | 1 | 0 | 1 |", report)

    def test_reviewed_worklist_and_primary_blockers(self):
        self.assertEqual(Counter(r["status"] for r in ROWS), {"ported": 139, "blocked": 130})
        counts = parity.v06_worklist.counts(ROWS)
        self.assertEqual(counts["blockers"], {
            "native_missing": 0, "handler_missing": 41, "behavior_unknown": 55,
            "ui_model_search": 1, "pose_data": 1, "other": 32,
        })
        for row in ROWS:
            if row["ref"] == "128":
                arg = re.search(r"arg=(\d+)", row["binding"])
                if arg and int(arg[1]) in range(31, 37):
                    self.assertEqual((row["status"], row["reason"]), ("blocked", "six-pack carry queue"))
                else:
                    self.assertEqual((row["status"], row["module"], row["handler"], row["case"]),
                                     ("ported", "consumables_effects", "consumables_effects_tick",
                                      "Effects.test_table_to_inventory"))
        for status, blocker in [("blocked", ""), ("blocked", "typo"), ("ported", "other")]:
            with self.subTest(status=status, blocker=blocker), self.assertRaises(ValueError):
                parity.v06_worklist.counts([dict(status=status, blocker=blocker)])

    def test_missing_host_case_is_red(self):
        broken = [{"module": "self_camera", "case": "Camera.test_nonexistent_example"}]
        self.assertIn("self_camera", asyncio.run(parity.run_hosts(broken)))

    def test_handler_is_required_even_with_a_passing_host_suite(self):
        item = parity.Item("kExample", "Switch", "type=2", "needs", "needs confirmation")
        row = dict(table=item.table, label=item.label, binding=item.binding, status="ported",
                   marker=item.marker, reason="", module="foo", handler="tick", case="Foo.test_tick")
        parity.check_row(row, [item], {"foo": {"tick"}})
        with self.assertRaisesRegex(AssertionError, "no definition"):
            parity.check_row(row, [item], {"foo": {"other"}})

    def test_bad_inventory_or_source_is_red(self):
        item = parity.Item("kExample", "Launch", "type=0 action=55 arg=6", "needs",
                           "/* effect: needs a producer */")
        row = dict(table=item.table, label=item.label, binding=item.binding,
                   marker=item.marker, status="blocked", reason="a producer",
                   module="", handler="", case="")
        parity.check_row(row, [item], {})
        for change in (dict(label="Gone"), dict(table="Wrong"), dict(binding="type=0"),
                       dict(reason=""), dict(reason="something else"), dict(status="open"),
                       dict(status="ported"), dict(marker="connected")):
            with self.subTest(change=change), self.assertRaises(AssertionError):
                parity.check_row({**row, **change}, [item], {})
        with self.assertRaises(AssertionError):
            parity.check_row(row, [item, item], {})

    def test_prototypes_and_comments_are_not_handlers(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "module.c"
            path.write_text("void prototype(void); /* int fake(void) { return 1; } */\n"
                            "static int live(void) { return 1; }\n", encoding="utf-8")
            self.assertEqual(parity.functions(path), {"live"})

    def test_only_active_initializers_and_their_own_annotations_count(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "menu_sample.c"
            path.write_text('''
#include "tables.h"
/* effect: needs ... is not itself a row. */
const MenuItem kExample[] = {
    /* effect: needs a producer */
    {0, 0, 55, 0, 6, "Launch"},
#if 0
    {.type = 0, .label = "Disabled"},
#endif
    /* {.type = 0, .label = "Commented"}, */
    {.type = 2, .label = "Switch"}, /* effect: open missing consumer */
};
''', encoding="utf-8")
            items = parity.read_table(path)
            self.assertEqual([(i.table, i.label, i.marker) for i in items], [
                ("kExample", "Launch", "needs"), ("kExample", "Switch", "open")])
            self.assertIn("action=55", items[0].binding)
            self.assertIn("arg=6", items[0].binding)


class Consumables(unittest.TestCase):
    def test_inventory_evidence_and_negative_paths(self):
        # The CSV runs the positive table sweep. Refusals and partial effects are not ports.
        cases = ["Source.test_every_native_cites_its_v06_call_site",
                 "Effects.test_reject_invalid_settings_refused_give_and_changed_owner",
                 "Effects.test_ground_is_left_as_a_request",
                 "Effects.test_missing_inventory_item_or_player_gives_nothing",
                 "Effects.test_give_then_hand_use_after_eleven_frames",
                 "Effects.test_body_armor_refills_the_six_slots",
                 "Effects.test_ammo_pack_walks_the_owned_firearms",
                 "Effects.test_explosives_pack_sets_the_ammo_item_to_its_maximum",
                 "Effects.test_a_busy_ped_is_cleared_at_most_three_times",
                 "Effects.test_six_pack_is_given_without_the_carried_prop"]
        targets = [dict(module="consumables_effects", case=c) for c in cases]
        targets.append(dict(module="consumables_menu", case="MenuRows.test_action_61_and_the_page_titles_are_wired"))
        self.assertEqual(asyncio.run(parity.run_hosts(targets)), {})


class SelfW01(unittest.TestCase):
    def test_self_routes_cleanup_and_refusals(self):
        # Also exercise blocked controls without counting a refusal or fallback as a port.
        cases = {
            "self_menu": ["SelfMenu.test_runtime_routes_self_rows_and_ticks"],
            "self_camera": ["Camera.test_disable_restores_zero_once", "Camera.test_idle_never_resets_camera",
                            "Camera.test_pre_existing_first_person_survives_both_cycles",
                            "Camera.test_first_apply_after_idle_checks_current_vehicle"],
            "self_focus": ["SelfFocus.test_reference_operands", "SelfFocus.test_menu_meter_ratio_and_undo",
                           "SelfFocus.test_component_filters", "SelfFocus.test_undo_belongs_to_ped_and_component",
                           "SelfFocus.test_focus_on_any_model_stays_inert"],
            "self_move": ["SelfMove.test_menu_speed_wrap_blocked_ray_and_idle"],
            "self_swim": ["Swim.test_free_swim_step_probe_and_place", "Swim.test_blocked_hit_rejects_the_step"],
            "self_stealth": ["Stealth.test_off_does_nothing", "Stealth.test_release_restores_flag_and_ignores"],
            "self_stance": ["Stance.test_menu_crouch_to_action_and_off", "Stance.test_menu_refresh_and_player_change",
                            "Stance.test_menu_never_releases_an_unowned_controller"],
            "abilities_more": ["Abilities.test_superman_sequence"],
            "loose_rows": ["LooseRows.test_flight_gate"],
            "self_noclip": ["Noclip.test_superman_fallback_is_on_foot_only",
                            "Noclip.test_superman_reanchors_after_character_swap",
                            "Noclip.test_superman_off_does_not_restore_on_replacement"],
        }
        targets = [dict(module=m, case=c) for m, selectors in cases.items() for c in selectors]
        failures = asyncio.run(parity.run_hosts(targets))
        for module, error in failures.items():
            with self.subTest(module=module):
                self.fail(error)


class MenuRows(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sources = {r["file"] for r in ROWS}
        cls.tables = {}
        for path in (parity.SRC / "tables").glob("menu_*.c"):
            if path.name in sources or re.search(r"effect:\s*(needs|open)\b|v06-parity", path.read_text()):
                cls.tables[path.name] = parity.read_table(path)
        cls.failures = asyncio.run(parity.run_hosts(ROWS))
        cls.definitions = {m: parity.functions(parity.SRC / f"{m}.c")
                           for m in {r["module"] for r in ROWS if r["module"]}}

    def test_inventory_is_complete(self):
        refs = Counter(int(r["ref"]) for r in ROWS)
        # Four old scanner hits were introductory comments, not MenuItems.
        baseline = set(range(1, 199)) - {10, 59, 84, 105}
        self.assertEqual({n for n in refs if n <= 198}, baseline)
        self.assertEqual({n: count for n, count in refs.items() if count > 1}, {128: 76})
        keys = {(r["file"], r["table"], r["label"]) for r in ROWS}
        self.assertEqual(len(keys), len(ROWS), "duplicate fixture key")
        marked = {(file, i.table, i.label) for file, items in self.tables.items() for i in items
                  if i.marker in {"needs", "partial", "open"} or "v06-parity" in i.note}
        self.assertFalse(marked - keys, f"untracked menu rows: {sorted(marked - keys)}")


def row_test(row):
    def test(self):
        parity.check_row(row, self.tables[row["file"]], self.definitions)
        if row["module"] in self.failures:
            self.fail(f"host suite {row['module']} failed:\n{self.failures[row['module']]}")
    return test


for entry in ROWS:
    name = "test_{ref}_{table}_{label}".format(**entry)
    method = re.sub(r"\W+", "_", name)
    if hasattr(MenuRows, method):
        raise ValueError(f"duplicate test name: {method}")
    setattr(MenuRows, method, row_test(entry))


if __name__ == "__main__":
    result = unittest.main(exit=False).result
    if os.environ.get("V06_REPORT"):
        report = parity.summary(ROWS, result.wasSuccessful())
        Path(os.environ["V06_REPORT"]).write_text(report, encoding="utf-8")
        print(report)
    raise SystemExit(not result.wasSuccessful())
