"""Resolve actions with the menu's own page, argument and worklist constraints."""
from collections import Counter, defaultdict
import csv
import json
import re
from typing import Optional

from menu_source import clean, rows  # type: ignore[import-not-found]  # sibling parity tool

# For dynamic registries not in kPages. Resolve symbols against this checkout.
DYNAMIC = {
    "Self Menu": "OL_SELF_PAGE", "Health & body": "OL_SELF_HEALTH_PAGE",
    "Movement": "OL_SELF_MOVE_PAGE", "Abilities": "OL_SELF_ABILITIES_PAGE",
    "Bodyguard Menu": "BODYGUARD_MENU_PAGE", "Weapon Menu": "WEAPON_MENU_PAGE",
    "Inventory": "WEAPON_INVENTORY_PAGE", "Stats Menu": "STATS_MENU_PAGE",
    "ViceOnline Menu": "OL_VICEONLINE_PAGE", "Session options": "OL_VICEONLINE_OPTIONS_PAGE",
    "Mission Replay": "OL_PATCHES_MISSION_PAGE", "Radio Menu": "GAMEMODS_PAGE_105",
    "Spawn Entity Into World": "SPOONER_MENU_PAGE_SPAWN", "Garage slot": "XML_SLOTS_GARAGE_PAGE",
    "Saved locations": "47", "Saved cars (XML files)": "COMMUNITY_GARAGE_MENU_PAGE",
    "Model favorites (XML)": "COMMUNITY_FAVORITES_MENU_PAGE",
    "Saved outfits (XML)": "COMMUNITY_OUTFIT_MENU_PAGE", "Outfit presets": "OL_PM_PRESETS_PAGE",
    "Spooner maps": "XML_SLOTS_MAPS_PAGE", "Spooner vehicles": "XML_SLOTS_VEHICLES_PAGE",
}
# A parity group can combine several live pages (e.g. kPlayer and kPmOptions).
# Bind the owning registry table, not a similarly titled static page.
TABLE_PAGES = {
    "kBodyguardAnimations": "BODYGUARD_ANIMATIONS_PAGE", "kBodyguardFace": "BODYGUARD_FACE_PAGE",
    "kBodyguardAttackers": "BODYGUARD_ATTACKERS_PAGE", "kBodyguardOtherPeds": "BODYGUARD_OTHER_PEDS_PAGE",
    "kBodyguardPlayerActions": "BODYGUARD_PLAYER_ACTIONS_PAGE", "kSelfLook": "OL_SELF_LOOK_PAGE",
    "kPmOptions": "OL_PM_OPTIONS_PAGE", "kPmJason": "OL_PM_JASON_PAGE", "kPmLucia": "OL_PM_LUCIA_PAGE",
    "kCameraView": "CAMERA_VIEW_PAGE", "kCameraGrading": "CAMERA_GRADING_PAGE",
    "kGamemods228": "GAMEMODS_PAGE_228", "kIpl219": "IPL_PAGE_219", "kParticles156": "PARTICLES_PAGE_156",
    "kOlSettingsLayout": "OL_SETTINGS_LAYOUT_PAGE", "kXmlOutfitSlot": "XML_SLOTS_OUTFIT_PAGE",
    "kSpoonerRoot": "SPOONER_MENU_PAGE_OBJECTS", "kSpoonerRemove": "SPOONER_MENU_PAGE_REMOVE",
    "kSpoonerTowing": "SPOONER_MENU_PAGE_TOWING", "kWorldRestPedGod": "OL_WORLD_PED_GOD_PAGE",
    "kTeleportRestVehicles": "TELEPORT_REST_VEHICLES_PAGE", "kVehsubExtras": "OL_VEHSUB_EXTRAS_PAGE",
    "kVehsubSpawnOptions": "OL_VEHSUB_SPAWN_OPTIONS_PAGE", "kVehsubStance": "OL_VEHSUB_STANCE_PAGE",
    "kWantedRows": "WANTED_MENU_PAGE",
}
# Explicit aliases, never fuzzy matches. Position here saves an XML file, NOT
# Teleport Menu's action 6. Cross uses the current dynamic row, not index zero.
INLINE = {
    ("Saved locations", "Reload folder"): "203",
    ("Saved locations", "Save current position"): "206",
    ("Saved locations", "Cross on a location"): "202",
    ("Model favorites (XML)", "Reload folder"): "COMMUNITY_FAVORITES_MENU_RELOAD",
    ("Model favorites (XML)", "Cross on a list"): "COMMUNITY_FAVORITES_MENU_READ",
    ("Saved cars (XML files)", "Reload folder"): "COMMUNITY_PRESETS_MENU_RELOAD",
    ("Saved cars (XML files)", "Cross on a car"): "COMMUNITY_PRESETS_MENU_READ",
    ("Saved outfits (XML)", "Reload folder"): "COMMUNITY_PRESETS_MENU_RELOAD",
    ("Saved outfits (XML)", "Cross on an outfit"): "COMMUNITY_PRESETS_MENU_READ",
}
LINKS = {("World Menu", "Chaos & Zombies"): "Chaos & zombies",
         ("World Menu", "Sky & Physics"): "World & sky",
         ("Garage Menu", "Old garage slots"): "Garage slot"}
WIDGETS = {
    "Language file": 2, "Random look per guard": 2, "Show bars": 2, "Guard to delete": 3, "Garage bank": 3,
    "Difficulty": 4, "Spawn speed": 3, "Menu hue": 3, "Station in every car": 4,
}
PATTERNS = [("native-call", r"\bnative\b"), ("weapon", r"\b(weapon|pickup|ammo)"),
            ("teleport", r"\b(teleport|waypoint|saved locations)"), ("spawn", r"\bspawn"),
            ("stat", r"\bstats?\b"), ("script", r"\b(script|plugin)"),
            ("toggle", r"\b(toggle|show|enable|disable)\b"), ("file", r"\b(save|load|reload|xml|export)")]


def family(page, key):
    return next((name for name, regex in PATTERNS if re.search(regex, key + " " + page, re.I)), "menu")


def catalog(root):
    src = root / "LeonidaMenu/src"
    symbols = defaultdict(set)
    for path in sorted(src.glob("*.h")):
        header = clean(path.read_text())
        for name, n in re.findall(r"^#define\s+(\w+)[ \t]+(\d+)\b", header, re.M):
            symbols[name].add(int(n))
        for name, n in re.findall(r"\b([A-Z_0-9]*PAGE[A-Z_0-9]*)\s*=\s*(\d+)\s*[,}]", header):
            symbols[name].add(int(n))

        if path.name == "spooner_browser.h":
            for name, n in re.findall(r"\b(OL_SPOONER_\w+)\s*=\s*(\d+)\s*[,}]", header):
                symbols[name].add(int(n))
        if path.name == "spooner_menu.h":
            # Accept only the simple, contiguous action enum. Never skip a member.
            match = re.search(r"enum\s*\{\s*(SPOONER_MENU_ACTION_\w+)\s*=\s*(\d+)\s*,"
                              r"((?:\s*SPOONER_MENU_ACTION_\w+\s*,)*)\s*\}", header)
            if match:
                names = [match[1]] + re.findall(r"SPOONER_MENU_ACTION_\w+", match[3])
                for n, name in enumerate(names, int(match[2])):
                    symbols[name].add(n)

    def number(token):
        if re.fullmatch(r"-?\d+", token):
            return int(token)
        candidates = symbols.get(token, set())
        return next(iter(candidates)) if len(candidates) == 1 else None

    pages = json.loads((root / "tools/parity/pages.json").read_bytes())
    ids = {p: number(symbol) for p, symbol in DYNAMIC.items()}
    body = clean((src / "tables/menu_pages.c").read_text()).split("const MenuPage kPages[")[1].split("};", 1)[0]
    for n, table in enumerate(re.findall(r"\{\s*(\w+)\s*,", body)):
        if table in pages:
            ids[pages[table]] = n
    bindings = defaultdict(list)
    for path in sorted((src / "tables").glob("menu_*.*")):
        if path.name == "menu_objectdb.c" or path.suffix not in (".c", ".inc"):
            continue
        text = path.read_text()
        lines = text.splitlines()
        for table, key, fields, pending, line in rows(text):
            # The parity parser needs only CMD's action. Dispatch needs arg too.
            if path.name == "menu_xml_slots.c" and "CMD(" in lines[line - 1]:
                arg = re.search(r",\s*(-?\d+)\s*\)\s*,", lines[line - 1])
                fields["arg"] = arg[1] if arg else ""
            if table in pages:
                bindings[pages[table], key].append((table, fields, pending, f"{path.name}:{line}"))
    with (root / "tests/data/v06_rows.csv").open(encoding="utf-8", newline="") as stream:
        blocked = {(r["table"], r["label"]): r["reason"] for r in csv.DictReader(stream)
                   if r["status"] != "ported"}
    return ids, bindings, blocked, number


def resolve(task, ids, bindings, blocked, number, src):
    page, key = pair = task["page"], task["key"]
    source = ids.get(page)
    kind = family(page, key)

    def route(mode, typ, reason, action: Optional[int] = 0, arg: Optional[int] = 0,
              target: Optional[int] = 0, argument="fixed"):
        handler = {0: "run_action", 1: "pad_enter", 2: "change", 3: "change", 4: "change"}.get(typ)
        desc = dict(mode=mode, family=kind, handler=handler, source=source, type=typ,
                    target=target, action=action, arg=arg, argument=argument, reason=reason)
        if mode == "new_action_type":
            name = task["test_name"][5:]
            desc["signature"] = f"bool {name}(int32_t page, const MenuItem *item, int32_t selection)"
        return desc

    options = bindings.get(pair, [])
    if len(options) == 1:
        table, fields, pending, where = options[0]
        if table in TABLE_PAGES:
            source = number(TABLE_PAGES[table])
        typ, action, arg, target = [number(fields.get(k, "0")) for k in ("type", "action", "arg", "page")]
        if pending or (table, key) in blocked:
            return route("blocked", typ, blocked.get((table, key), "pending effect: " + where), action, arg, target)
        # The static parity scanner does not follow enqueue(). The queue accepts
        # precisely these two pairs on this page. Never synthesize a command.
        queue = (table == "kViceOnline" and action == 57 and (key, arg) in
                 (("Leave session", 103), ("Send message", 106)) and
                 "viceonline_menu_enqueue(" in src["pad.c"] and f"arg == {arg}" in src["viceonline_menu.c"])
        if (task["status"] == "implemented" or queue) and source is not None and (
                typ in range(5) and action is not None and arg is not None and target is not None
                and 0 <= action <= 255 and 0 <= target <= 255 and -(2**31) <= arg < 2**31
                and (typ != 0 or action) and (typ != 1 or target)):
            return route("auto", typ, where, action, arg, target, "live_widget" if typ >= 2 else "fixed")
        return route("needs_binding", typ, "verify source/consumer: " + where, action, arg, target)
    if options:
        return route("needs_binding", None, "ambiguous table row")
    if pair in INLINE:
        token = INLINE[pair]
        action = number(token)
        dynamic = key.startswith("Cross on ")
        if (source is not None and action and 0 < action <= 255 and f"case {token}:" in src["pad.c"]
                and any(f".action = {token}," in src[f] for f in ("items.c", "community_presets_menu.c",
                                                                   "community_favorites_menu.c"))):
            return route("auto", 0, "dynamic menu: " + token, action, argument="selected_row" if dynamic else "fixed")
        return route("needs_binding", 0, "missing dynamic action: " + token)
    if pair == ("Settings", "Saved settings"):
        return route("display", 5, "g_settings_status")
    if pair == ("Settings", "Language"):
        return route("needs_binding", 5, "language loader status text")
    child = LINKS.get(pair) or key
    if child in ids or key.endswith(" Menu") or child == "Hunger & thirst":
        target = ids.get(child)
        if target and source is not None and source != target and (pair in LINKS or task["status"] == "implemented"):
            return route("auto", 1, "registered submenu: " + child, target=target)
        return route("parameterized", 1, "register/verify page: " + child, target=target)
    widget = WIDGETS.get(key)
    if not widget and re.search(r"\s\([^)]*(min|%|/s)\)$", key):
        widget = 3
    if not widget and re.match(r"(Show|Toggle|Enable|Disable) ", key):
        widget = 2
    if widget:
        return route("parameterized", widget, "bind value, limits/choices and consumer", argument="binding")
    if page in ("Spooner maps", "Spooner vehicles") and key.startswith(("Reload folder", "Save ", "Cross on ")):
        # The old decoder page numbers differ from the current XML slots pages.
        suffix = 0x40 if page == "Spooner maps" else 0x50
        arg = 0x100 if key.startswith("Cross on ") else suffix + int(key.startswith("Save "))
        return route("needs_binding", 0, "spooner_files_decode is a codec, not a live browser", 67, arg,
                     argument="base_plus_file_index" if arg == 0x100 else "fixed")
    if pair == ("Lua/Luau Plugins Menu", "Reload script"):
        return route("needs_binding", 0, "vise_script_manager_reload requires a manager and script-thread handoff")
    if pair == ("Model favorites (XML)", "Save my favorites as a list"):
        return route("needs_binding", 0, "community_favorites_flow_save needs an owned favorites snapshot")
    return route("new_action_type", None, "no verified page-scoped operation")


def bind(root, spec):
    sources = {n: clean((root / "LeonidaMenu/src" / n).read_text()) for n in
               ("items.c", "pad.c", "community_presets_menu.c", "community_favorites_menu.c", "viceonline_menu.c")}
    lookup = catalog(root)
    spec["items"].sort(key=lambda t: (t["page"], t["key"]))
    for i, t in enumerate(spec["items"]):
        t["index"] = i
        a = t["action"] = resolve(t, *lookup, sources)
        if a["mode"] == "display" or a["type"] == 5:
            t["acceptance"] = "Show the current status text and refuse activation."
        elif a["mode"] == "blocked":
            t["acceptance"] = "Reject dispatch until the worklist blocker is resolved: " + a["reason"]
        elif a["mode"] in ("auto", "parameterized"):
            t["acceptance"] = f"Reach {a['handler']} once on the right page; refuse the wrong page. " + t["acceptance"]
    spec["dispatch"] = dict(Counter(t["action"]["mode"] for t in spec["items"]))