"""Host-only tests of the searchable catalog and portable favorites."""
import json
from pathlib import Path
import unittest

import menu_index
from menu_index import MenuEntry, MenuIndex


class SearchTests(unittest.TestCase):
    def test_ranked_query_and_kind_filter_are_independent_of_input_order(self):
        rows = [
            MenuEntry("location", "3", "Cove", ("Long Bay", "Cove")),
            MenuEntry("vehicle", "1", "Bay", ("Spawn", "Bay")),
            MenuEntry("location", "2", "Bay View", ("Places", "Bay View")),
            MenuEntry("outfit", "1", "Old Bay", ("Ready outfits", "Old Bay")),
            MenuEntry("location", "4", "Bay View", ("Secrets", "Bay View")),
        ]
        index = MenuIndex(reversed(rows))
        self.assertEqual(index.search(" BAY! "), (rows[1], rows[2], rows[4], rows[3], rows[0]))
        self.assertEqual(index.search("secrets view bay"), (rows[4],))
        self.assertEqual(index.search("bay", kind="location", limit=1), (rows[2],))
        self.assertEqual(index.search("bay", limit=0), ())
        self.assertEqual(index.search("missing"), ())
        self.assertEqual(index.search(""), MenuIndex(rows).search(""))
        self.assertNotEqual(rows[1].id, rows[3].id)
        self.assertIs(index.get(rows[1].id), rows[1])


class SourceTests(unittest.TestCase):
    def test_hand_written_designated_rows_parse_like_generated_rows(self):
        # menu_pages.c now mixes the generated positional rows with hand written designated ones (kTeleport, kMisc).
        item = menu_index._positional_item('.type = 1, .page = 12, .arg = 1, .label = "Nightclubs"')
        self.assertEqual(item, (1, 12, 1, "Nightclubs"))
        self.assertEqual(menu_index._positional_item('.type = 0, .action = 55, .arg = 8, .label = "Reveal map"'),
                         (0, 0, 8, "Reveal map"))
        page = menu_index._positional_item('.type = 1, .page = TELEPORT_REST_VEHICLES_PAGE, .label = "Vehicles"')
        self.assertEqual(page[1], "TELEPORT_REST_VEHICLES_PAGE")
        with self.assertRaises(ValueError):
            menu_index._positional_item('.label = "no type"')
        with self.assertRaises(ValueError):
            menu_index._positional_item('"not an item at all"')

    def test_locations_keep_distinct_menu_paths_for_shared_destinations(self):
        index = menu_index.load_menu_index()
        locations = index.search("Delights Cabaret", kind="location", limit=2)
        self.assertEqual(len(locations), 2)
        self.assertEqual({row.path[2] for row in locations}, {"Places"})
        self.assertEqual(len({row.path for row in locations}), 2)
        self.assertEqual(len({row.id for row in locations}), 2)
        self.assertEqual(len(index.search(kind="location")), 1563 + 566)
        self.assertEqual(index.search("Salon Perez", kind="location")[0].label, "Salon Pérez")
        self.assertIsNone(index.datasets["live_map_locations"].count)

    def test_location_favorites_survive_source_row_and_blob_reordering(self):
        pages = r'''
const MenuItem kMain[1] = {
    {1, 11, 0, 0, 0, "Teleport", 0},
};
const MenuItem kTeleport[1] = {
    {1, 12, 0, 0, 0, "Places", 0},
};
'''
        template = r'''
const PlaceRow kPlaces[2] = {{
    {{0x1p+{first}f, 0x1p+1f, 0x0p+0f, 0x0p+0f, 0u, 0u, 0u, 0u}},
    {{0x1p+{second}f, 0x1p+1f, 0x0p+0f, 0x0p+0f, 4u, 0u, 0u, 0u}},
}};
const CategoryRow kPlaceCats[1] = {{
    {{8u, 0u, 2u, 0u}},
}};
const char kPlaceText[13] = "{words}\000Gate\000";
'''
        before = template.format(first=0, second=1, words=r"Bay\000Cay")
        changed = template.format(first=1, second=0, words=r"Cay\000Bay")
        index = MenuIndex(menu_index._locations(pages, before))
        (bay,) = index.search("bay")
        wire = menu_index.Favorites().add(bay.id).to_json()
        rebuilt = MenuIndex(menu_index._locations(pages, changed))
        self.assertEqual(menu_index.Favorites.from_json(wire).resolve(rebuilt), (bay,))

    def test_vehicle_local_labels_and_hash_fallback_are_searchable(self):
        index = menu_index.load_menu_index()
        (named,) = index.search("Transgressor", kind="vehicle")
        self.assertEqual(named.path[:3], ("Main", "Vehicle Menu", "Spawn Vehicle"))
        (hashed,) = index.search("0x4ee74355", kind="vehicle")
        self.assertEqual(hashed.label, "Vehicle 0x4EE74355")
        self.assertEqual(hashed.id, "vehicle:4ee74355")
        self.assertEqual(index.datasets["vehicle_spawn"].count, 327)
        self.assertIsNone(index.datasets["live_vehicle_labels"].count)

    def test_outfit_name_lookup_is_not_mislabeled_as_live_inventory(self):
        index = menu_index.load_menu_index()
        outfit = index.get("outfit:00057ec3")
        assert outfit is not None
        self.assertEqual(outfit.path, ("Main", "Player Model Menu", "Outfit Changer",
                                       "Ready outfits", "Meet the Heders 000"))
        self.assertEqual(index.datasets["outfit_names"].count, 1404)
        self.assertIsNone(index.datasets["live_outfits"].count)

    def test_settings_use_registered_path_and_binding_key(self):
        index = menu_index.load_menu_index()
        (anchor,) = index.search("settings anchor", kind="setting")
        self.assertEqual(anchor.path, ("Main", "Settings Menu", "Layout", "Anchor"))
        (load,) = index.search("settings load on start", kind="setting")
        self.assertEqual(load.path, ("Main", "Settings Menu", "Load on start"))
        (status,) = [e for e in index.search("status", kind="setting") if e.key.startswith("action-") is False and e.label == "Status"]
        self.assertEqual(status.path, ("Main", "Settings Menu", "Status"))
        (reset,) = index.search("settings reset layout", kind="setting")
        self.assertEqual(reset.path, ("Main", "Settings Menu", "Layout", "Reset layout"))
        self.assertEqual(anchor.id, "setting:g_menuAnchor")
        self.assertEqual(index.datasets["settings"].count, len(index.search(kind="setting")))
        self.assertEqual(index.datasets["settings"].count, 13)
        self.assertIsNone(index.datasets["saved_locations"].count)
        self.assertIn("runtime", index.datasets["saved_locations"].reason)

    def test_missing_source_is_reported_instead_of_an_empty_available_catalog(self):
        index = menu_index.load_menu_index(Path(__file__) / "absent-checkout")
        self.assertEqual(index.search(), ())
        self.assertIsNone(index.datasets["settings"].count)
        self.assertIn("menu_pages.c", index.datasets["settings"].reason)


class FavoritesTests(unittest.TestCase):
    def test_round_trip_resolves_current_metadata_and_retains_missing_ids(self):
        old = MenuEntry("vehicle", "beef", "Old label", ("Spawn", "Old label"))
        moved = MenuEntry("vehicle", "beef", "New label", ("New path", "New label"))
        other = MenuEntry("outfit", "beef", "Outfit", ("Ready outfits", "Outfit"))
        favorites = menu_index.Favorites().add(old.id).add(other.id).add(old.id)
        wire = favorites.to_json()
        self.assertEqual(json.loads(wire), {"version": 1, "ids": [old.id, other.id]})
        restored = menu_index.Favorites.from_json(wire)
        self.assertEqual(restored.resolve(MenuIndex([moved])), (moved, None))
        self.assertEqual(restored.resolve(MenuIndex([other, moved])), (moved, other))
        self.assertEqual(restored.remove(old.id).ids, (other.id,))
        self.assertEqual(restored.ids, (old.id, other.id))

    def test_invalid_favorites_document_is_rejected(self):
        for wire in ('[]', '{"version":true,"ids":[]}', '{"version":2,"ids":[]}',
                     '{"version":1,"ids":"vehicle:1"}', '{"version":1,"ids":["location:"]}',
                     '{"version":1,"ids":["vehicle:1","vehicle:1"]}'):
            with self.subTest(wire=wire), self.assertRaises(ValueError):
                menu_index.Favorites.from_json(wire)


if __name__ == "__main__":
    unittest.main()
