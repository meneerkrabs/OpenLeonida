"""One v0.6 contract per menu row, plus regression tests for the gate itself."""
import asyncio
import csv
import os
import re
import runpy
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
        self.assertIn("| 0 | 1 | 0 | 0 | 1 |", report)

    def test_reviewed_worklist_and_primary_blockers(self):
        self.assertEqual(Counter(r["status"] for r in ROWS), {"ported": 189, "blocked": 79, "retired": 1})
        bulk, = [r for r in ROWS if r["ref"] == "12"]
        self.assertEqual((bulk["label"], bulk["status"], bulk["reason"], bulk["module"], bulk["case"]),
                         ("Give all weapons", "retired", "removed upstream in v0.7.1", "", ""))
        counts = parity.v06_worklist.counts(ROWS)
        self.assertEqual(counts["blockers"], {
            "native_missing": 0, "handler_missing": 26, "behavior_unknown": 27,
            "ui_model_search": 1, "pose_data": 0, "other": 25,
        })
        forcefield, = [r for r in ROWS if r["ref"] == "168"]
        self.assertEqual((forcefield["status"], forcefield["module"], forcefield["handler"],
                          forcefield["case"], forcefield["blocker"]),
                         ("ported", "fun_pinball", "fun_pinball_tick",
                          "Pinball.test_forcefield_push_runs_the_walks_at_index_zero", ""))
        superman, = [r for r in ROWS if r["ref"] == "163"]
        carpet, = [r for r in ROWS if r["ref"] == "177"]
        self.assertEqual((superman["status"], superman["module"], superman["handler"], superman["case"]),
                         ("ported", "self_noclip", "self_superman_pose_tick",
                          "Noclip.test_superman_pose_follows_the_flight_and_releases_on_the_same_ped"))
        self.assertEqual((carpet["status"], carpet["module"], carpet["handler"], carpet["case"]),
                         ("ported", "self_air", "self_air_surface_tick",
                          "Air.test_surface_carpet_alone_hovers_in_air_and_off_stops"))
        aim_at, = [r for r in ROWS if r["ref"] == "23"]
        self.assertEqual((aim_at["status"], aim_at["module"], aim_at["handler"], aim_at["case"]),
                         ("ported", "weapon_aimbot2", "aim_point",
                          "Aimbot2.test_aim_at_fraction_switches_the_pitch"))
        funny = [r for r in ROWS if r["ref"] in {"102", "103", "104"}]
        self.assertEqual([(r["status"], r["module"], r["handler"]) for r in funny],
                         [("ported", "nearby_more", "nearby_more_funny_tick")] * 3)
        self.assertEqual([r["case"] for r in funny], [
            "Funny.test_hide_spawn_attach_reheight_and_release",
            "Funny.test_hide_spawn_attach_reheight_and_release",
            "Funny.test_off_and_on_foot_touch_nothing_and_refuse_once"])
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

    def test_retired_row_must_stay_gone(self):
        row = dict(table="kExample", label="Grant", binding="type=0 action=41 arg=3", marker="needs",
                   status="retired", reason="removed upstream", module="", handler="", case="")
        other = parity.Item("kExample", "Other", "type=0 action=41 arg=5", "needs", "")
        parity.check_row(row, [other], {})
        for items, change in (
                ([parity.Item("kExample", "Grant", "type=0 action=99", "needs", "")], {}),
                ([parity.Item("kExample", "Renamed", row["binding"], "needs", "")], {}),
                ([other], dict(reason="")), ([other], dict(module="foo"))):
            with self.subTest(change=change, items=items), self.assertRaises(AssertionError):
                parity.check_row({**row, **change}, items, {})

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
                            "Noclip.test_superman_off_does_not_restore_on_replacement",
                            "Noclip.test_superman_pose_follows_the_flight_and_releases_on_the_same_ped",
                            "Noclip.test_superman_pose_without_room_or_clip_waits_and_a_vehicle_skips_the_clear",
                            "Noclip.test_superman_pose_never_moves_to_a_replacement_ped"],
        }
        targets = [dict(module=m, case=c) for m, selectors in cases.items() for c in selectors]
        failures = asyncio.run(parity.run_hosts(targets))
        for module, error in failures.items():
            with self.subTest(module=module):
                self.fail(error)


class Rest(unittest.TestCase):
    def test_native_pairs(self):
        # These are exact handler/hash identities, not signature or console proof.
        # Direct functions (e.g. inventory transactions) aren't dispatcher entries.
        tools = parity.SRC.parents[1] / "tools"
        candidates = runpy.run_path(str(tools / "v06_port.py"))["candidates"]
        registry = candidates(tools / "game/native_handlers.tsv",
                              tools / "romp/sdk-native-table/data/native_table.tsv")
        expected = {
            "weapon_loadout.c": {
                "WL_HELD": "0x465FE2ABC5781BB4",
                "WL_EQUIP": "0xAB6883F352096D4D",
            },
            "teleport_rest_effects.c": {
                "TR_CAR": "0xE5D157829F6B52FE",
                "TR_SPEED": "0x95BE623A0D24F67E",
                "TR_VELOCITY": "0x91692E90E3664484",
            },
            "weapon_funguns.c": {
                "H_ACTIVATE_PHYSICS": "0x0F1DF8CF8EFCEE52",
                "H_SET_VELOCITY": "0x91692E90E3664484",
                "H_DAMAGED_BY": "0xEEBC537984918413",
                "H_LAST_ATTACKER": "0xED6802C6E75C1611",
                "H_KILL_CALL": "0x742054EA53D89812",
            },
            "weapon_funguns2.c": {
                "H_VEHICLE": "0xE5D157829F6B52FE",
            },
            "abilities_more.h": {
                "AM_N_HEALTH": "0x158C3F087DC97878",
                "AM_N_WEAPON_ID": "0x465FE2ABC5781BB4",
                "AM_N_ANIM_PLAYING": "0x593B6EB7211B62A3",
                "AM_N_CLEAR_TASKS": "0xE9500D321E10C3ED",
                "AM_N_ANIM_RELEASE": "0xAC5CC2B9B89CEBAF",
                "AM_N_ANIM_REQUEST": "0xF280EAF2AC80BB34",
                "AM_N_ANIM_REQUEST2": "0xCDE06B4B579D5D52",
                "AM_N_ANIM_LOADED": "0xFF64BF35D8009017",
                "AM_N_TASK_PLAY": "0xB818030E885E113A",
            },
            "loose_rows.h": {
                "LR_H_EXPLOSION": "0x9B2B2FE927B56E85",
            },
            "self_possess.c": {
                "H_CHANGE_PED": "0x0AB768C90340657C",
                "H_PED_STATE": "0x7B4746AD264EF619",
            },
            "weapon_gameplay.c": {
                "W_CAMERA_ORIGIN": "0x13D4BE90ACAD1FDA",
                "W_RAY_START": "0x5CE1AA79C886F927",
                "W_RAY_GET": "0xAEF704E212175383",
            },
            "xhair_style.c": {
                "H_HELD_WEAPON": "0x465FE2ABC5781BB4",
            },
            "fun_ufo.c": {
                "H_MODEL_VALID": "0xF848F103C6D37271",
                "H_IN_VEHICLE": "0xE5D157829F6B52FE",
                "H_SHOW_PED": "0x37B27ED0E86B4B03",
                "H_FREEZE": "0x294E68AB82610485",
                "H_ATTACH": "0x54F86920946442C7",
                "H_COLLISION": "0xF6BAC47309907DF6",
                "H_DETACH": "0x4071352C9B321629",
            },
            "nearby_more.h": {
                "NM_N_GET_PED_VEHICLE": "0xE5D157829F6B52FE",
                "NM_N_CHECK": "0x805BFB3500369134",
                "NM_N_CAR_FLAG": "0x37B27ED0E86B4B03",
                "NM_N_DETACH": "0x4071352C9B321629",
                "NM_N_ATTACH_PREP": "0xF6BAC47309907DF6",
                "NM_N_ATTACH": "0x54F86920946442C7",
                "NM_N_STRIP_STEP": "0x9D26A0FB82422FB7",
            },
            "fun_pinball.c": {
                "H_STAT_SET": "0x3E81CFC1C0233E07",
                "H_FLAG_SET": "0xEC4B37BE93C4B292",
                "H_IN_VEHICLE": "0xE5D157829F6B52FE",
                "H_SECOND_PED": "0xDA47D31E9BE29968",
                "H_WAKE": "0x0F1DF8CF8EFCEE52",
                "H_FLAGGED": "0xA7E3A4AAB81B1688",
                "H_VELOCITY": "0x91692E90E3664484",
                "H_BLAST": "0xC5985661AC45DA60",
            },
            "fun_bloodgore.c": {
                "H_DECAL_STATE": "0x376D4AEC811ACEE7",
                "H_DECAL_SHOW": "0x40BE3B9CE6EC01B3",
                "H_CLEAR": "0x5A5BA7E8701DD98A",
                "H_SET": "0x1033B5D5ADC38651",
                "H_EXTRA_GORE": "0x0C1416C020317316",
            },
            "fun_extra2.h": {
                "FX2_N_WAKE": "0x0F1DF8CF8EFCEE52",
                "FX2_N_VELOCITY": "0x91692E90E3664484",
                "FX2_N_BH_EFFECT": "0xC5985661AC45DA60",
                "FX2_N_IN_VEHICLE": "0xE5D157829F6B52FE",
                "FX2_N_PED_FLAG": "0xA7E3A4AAB81B1688",
                "FX2_N_CAMERA": "0x13D4BE90ACAD1FDA",
            },
            "weapon_aimbot2.c": {
                "H_HELD_HASH": "0x465FE2ABC5781BB4",
            },
            "self_powers.c": {
                "H_PTFX_BONE_INDEX": "0x3893EDB145357016",
                "H_PTFX_LOOPED": "0x4F8D9BFB6F7973B3",
                "H_PTFX_REMOVE": "0x863676D6BA6A670A",
                "H_PTFX_ASSET_READY": "0x6EC70A299A448D0D",
                "H_PTFX_ASSET_SELECT": "0x3DCB22ED5EF24F80",
                "H_PTFX_EXISTS": "0x9E1770D5622A500A",
                "H_PTFX_TINT": "0x9E39EF33DC678603",
                "H_FIRE_GET": "0x05EF7715930F2528",
                "H_FIRE_SET": "0x9076F4470511F663",
            },
            "inventory_more.c": {
                "H_HAS_WEAPON": "0x770BD74372134FD0",
            },
        }
        seen = set()
        for source, symbols in expected.items():
            text = (parity.SRC / source).read_text()
            for symbol, key in symbols.items():
                with self.subTest(source=source, symbol=symbol):
                    value, = re.findall(rf"^#define {symbol}\s+(0x[0-9a-fA-F]+)u?\b", text, re.M)
                    address = int(value, 16)
                    self.assertEqual(registry[address][0], key)
                    seen.add(address)
        self.assertEqual(len(seen), 51)

    def test_script_tick_wiring(self):
        hooks = (parity.SRC / "hooks.c").read_text()
        tick = re.sub(r"/\*.*?\*/", "", hooks, flags=re.S).split("teleport_tick();", 1)[1]
        for call in ("xhair_style_tick((uint32_t)g_scriptFrame);", "fun_pinball_tick();",
                     "fun_bloodgore_tick();", "fun_ufo_tick();", "self_powers_tick();",
                     "weapon_loadout_tick();", "weapon_handling_tick();", "fx2_hole_tick();",
                     "fx2_nearby_gravity();"):
            self.assertEqual(tick.count(call), 1, call)
        self.assertLess(tick.index("veh_spawn_tick();"), tick.index("fun_ufo_tick();"))

    def test_second_pass_wiring(self):
        for file, calls in {
            "teleport.c": ("teleport_rest_menu_tick();", "viceonline_menu_tick();",
                           "self_possess_hold_tick(g_padButtons, weaponBlocked);",
                           "weapon_gameplay_tick((uint32_t)g_scriptFrame, weaponBlocked,",
                           "self_noclip_tick();", "self_superman_pose_tick();"),
            "hooks.c": ("nearby_more_funny_tick();",),
            "pad.c": ("*pad = weapon_gravity_filter(*pad,",),
            "hook_vehicle.inc": ("vehsub_spawn_height(pos.z, state.flags, state.indexed)",),
        }.items():
            text = re.sub(r"/\*.*?\*/", "", (parity.SRC / file).read_text(), flags=re.S)
            for call in calls:
                self.assertEqual(text.count(call), 1, call)

    def test_cleanup_and_refusals(self):
        cases = {
            "mcp_menu": ["McpMenu.test_preview_links_only_from_paint"],
            "spooner_browse": ["SpoonerBrowse.test_browser_database_trailer"],
            "fun_ufo": ["FlyUfo.test_busy_vehicle_request_is_preserved",
                        "FlyUfo.test_a_teleport_during_the_flight_tears_it_down",
                        "FlyUfo.test_the_local_ped_object_is_never_deleted"],
            "fun_bloodgore": ["BloodGore.test_the_same_flags_come_back_when_the_mode_leaves",
                              "BloodGore.test_back_to_game_restores_the_saved_fields",
                              "BloodGore.test_extra_gore_calls_blood_once_per_dead_ped_within_40_metres"],
            "fun_pinball": ["Pinball.test_off_restores_the_captured_state_once",
                            "Pinball.test_the_players_own_vehicle_and_a_missing_pool"],
            "self_powers": ["Powers.test_ghost_rider_restores_the_bit_it_found",
                            "Powers.test_ghost_rider_off_stops_the_three_effects",
                            "GhostWheels.test_ghost_rider_puts_fire_on_the_wheels_of_an_untouched_row"],
        }
        targets = [dict(module=m, case=c) for m in cases for c in cases[m]]
        self.assertEqual(asyncio.run(parity.run_hosts(targets)), {})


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
