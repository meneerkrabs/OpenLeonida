"""Suggest data-only menu descriptors for exact release parity pairs."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import sqlite3
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.parity import menu_source
from tools.menudsl import pack


def controls():
    """Use C tables as evidence of *shape*, never of an implemented effect."""
    pages = json.loads((ROOT / "tools/parity/pages.json").read_text(encoding="utf-8"))
    src = ROOT / "LeonidaMenu/src"
    camera = menu_source.clean((src / "camera_menu.c").read_text(encoding="utf-8"))
    world = (src / "world_rest_menu.h").read_text(encoding="utf-8")
    world = world.replace("\\\n", " ").partition("#define WORLD_REST_ROOT_ROWS")[2].partition("\n")[0]
    found = defaultdict(list)
    for path in sorted((src / "tables").glob("menu_*.*")):
        if path.suffix not in {".c", ".inc"} or path.name == "menu_objectdb.c":
            continue
        text = path.read_text(encoding="utf-8").replace("WORLD_REST_ROOT_ROWS", world)
        for table, key, row, _, _ in menu_source.rows(text):
            if table not in pages:
                continue
            page = pages[table]
            # Same delegated rows as the parity inventory, without status/veto scoring.
            if table == "kMisc" and key == "Post Effects Camera Menu" and "kMisc[0]" in camera:
                page = "View & Camera"
            if table == "kPostFx" and row.get("type") == "2" and "kPostFx[indices[row]]" in camera:
                page = "Screen Effects"
            found[page, key].append((table, row))
    # Fixed rows of dynamic providers. Only reviewed aliases participate;
    # never treat a selected file, status text or unported type-5 row as input.
    anchors = defaultdict(list)
    for pair, (_, table, _, _, label) in pack.OWNERS.items():
        if label:
            anchors[table, label].append(pair)
    # The patch-page aliases are empty labels in kPatches. Use only a
    # reviewed ordinary Screen Effects toggle, never a patch-page writer.
    for pair, (op, table, _, _, label) in pack.OWNERS.items():
        if op == "toggle":
            original = found[pair]
            if len(original) == 1 and original[0][0] == "kPatches" and set(original[0][1]) == {"label"}:
                found[pair] = list(found["Screen Effects", label])
    for provider in ("items.c", "community_favorites_menu.c", "community_presets_menu.c",
                     "tables/menu_settings.c", "tables/menu_bodyguard.c"):
        text = (src / provider).read_text(encoding="utf-8")
        for table, key, row, _, _ in menu_source.rows(text, include_status=True):
            for pair in anchors.get((table, key), ()):
                found[pair].append((table, row))
    return found


def action(op, *args):
    return {"op": op, "args": list(args)}


# Reviewed menus with a target different from the displayed label.
LINKS = {
    ("Main Menu", "Settings Menu"): "Settings",
    ("World Menu", "Sky & Physics"): "World & sky",
    ("Garage Menu", "Old garage slots"): "Garage slot",
    ("World Menu", "Chaos & Zombies"): "Chaos & zombies",
    ("Vehicle Menu", "Extras"): "Vehicle / Extras",
    ("Object Spooner Menu", "Extras"): "Spooner / Extras",
    ("Object Spooner Menu", "Settings"): "Spooner / Settings",
    ("XML Community Menu", "Teleport Menu"): "Saved locations",
    ("XML Community Menu", "Garage"): "Saved cars (XML files)",
    ("XML Community Menu", "Outfits"): "Saved outfits (XML)",
    ("XML Community Menu", "Model favorites"): "Model favorites (XML)",
}
SCRIPTS = ("Start script", "Stop script", "Reload script", "Refresh list", "Stop all scripts")
TARGETS = {
    ("Teleport Menu", "Teleport to waypoint"): 0,
    ("Teleport Menu", "Teleport to objective"): 1,
    ("Teleport Menu", "Teleport to saved position"): 2,
    ("Movement & height", "Teleport forward"): 3,
    ("Movement & height", "Teleport up"): 4,
    ("Movement & height", "Teleport to space (4 km)"): 5,
}


def command(pair, table, row):
    # C action numbers overlap. Match against the owning table, not a global ID.
    code = row.get("action")
    arg = row.get("arg", "0")
    if pair in TARGETS:
        return action("teleport", TARGETS[pair])
    if code == "CONSUMABLES_MENU_SPAWN":
        return action("spawn", int(arg))
    if pair == ("Inventory", "Give parachute"):
        return action("give_weapon", 0)
    if pair == ("Bodyguard Menu", "Give weapon to guards"):
        return action("give_weapon", 1)
    if (table, code) == ("kNotify", "18"):
        return action("notify", int(arg))
    if (table, code) in (("kIpl219", "70"), ("kWorldRestInteriors", "68")):
        return action("interior", int(table == "kWorldRestInteriors"),
                      255 if arg == "-1" else int(arg))
    if (table, code) == ("kWeatherPage", "20"):
        return action("weather", int(arg))
    if (table, code) == ("kWeatherPage", "21"):
        return dict(op="native_call", hash=pack.CLEAR, args=[])
    # hook_world.inc: fixed presets encode hour+1; 100/101 need live clock state.
    if (table, code) == ("kTime", "22") and 1 <= int(arg) <= 24:
        return dict(op="native_call", hash=pack.CLOCK, args=[int(arg) - 1, 0, 0, 0])
    return action("needs_new_action")


def describe(pair, matches, pages, reviewed):
    page, key = pair
    if page == "Lua/Luau Plugins Menu" and key in SCRIPTS:
        return action("run_script", SCRIPTS.index(key)), "reviewed plugin control"
    # A missing duplicate or a newly named page must never grant authority
    # to a reviewed non-action. Removing the notice requires explicit review.
    if pair in pack.NOTICES and pair not in pack.REFUSALS:
        op, reason = pack.NOTICES[pair]
        basis = matches[0][0] if len(matches) == 1 else "ambiguous" if matches else "no table match"
        return dict(op=op, args=[], reason=reason), basis
    route = pack.OWNERS.get(pair)
    if route and len(matches) != 1:
        return action("needs_new_action"), "ambiguous" if matches else "no table match"
    target = LINKS.get(pair, key)
    if not matches and target in pages and (page == "Main Menu" or reviewed):
        return action("submenu", target), "inferred link to placed page"
    # Separate modules may repeat the exact same navigation record.
    if matches and all(r.get("type") == "1" and r == matches[0][1] for _, r in matches):
        matches = matches[:1]
    if len(matches) != 1:
        return action("needs_new_action"), "ambiguous" if matches else "no table match"
    table, row = matches[0]
    kind = row.get("type", "0")
    arg = row.get("arg", "0")
    if route:
        op, source, code, expected, _ = route
        link = op == "owner_link"
        expected_kind = {"owner_link": "1", "owner_status": "5", "toggle": "2"}.get(op, "0")
        if pair in pack.STATUS_TEXT and row.get("text") != json.dumps(pack.STATUS_TEXT[pair]):
            return action("needs_new_action"), "notice mismatch"
        if (kind == expected_kind and (table, arg) == (source, expected)
                and row.get("page", "0") == (code if link else "0")
                and row.get("action", "0") == ("0" if link else code)):
            return action(op), table
        return action("needs_new_action"), "owner mismatch"
    if kind == "0":
        return command(pair, table, row), table
    if kind == "1" and target in pages and row.get("arg", "0") == "0":
        return action("submenu", target), table
    if kind in ("2", "3", "4"):
        if pair == ("Stats Menu", "Relationship points"):
            return action("set_stat", 0), table
        return action({"2": "toggle", "3": "slider", "4": "choice"}[kind]), table
    return action("needs_new_action"), table


def classify(data):
    if data["schema"] != 1 or not data["rows"]:
        raise ValueError("expected nonempty parity schema 1")
    groups = {r["page"]: [] for r in data["rows"]}
    evidence = controls()
    for row in data["rows"]:
        pair = row["page"], row["key"]
        descriptor, basis = describe(pair, evidence[pair], groups,
                                     row.get("source") == "reviewed hint")
        refusal = pack.REFUSALS.get(pair) if data["version"] == "v0.7.1" else None
        if refusal:
            if descriptor["op"] != "needs_new_action" or basis != refusal:
                raise ValueError(f"reviewed refusal drift: {pair!r}")
            descriptor = dict(action("disabled"), reason=pack.NOTICES[pair][1])
        when = "scripts_enabled" if descriptor["op"] == "run_script" else "always"
        item = dict(key=row["key"], when=when, action=descriptor, evidence=basis)
        if descriptor["op"] == "owner_status" and pair in pack.STATUS_TEXT:
            item["notice"] = pack.STATUS_TEXT[pair]
        if "config" in row:
            item["config"] = row["config"]
        groups[row["page"]].append(item)
    order = sorted(groups, key=lambda p: p != "Main Menu")
    return dict(schema=1, version=data["version"],
                pages=[dict(name=p, rows=groups[p]) for p in order])


def navigation(pages):
    """Append only compiled links between present pages, never hide a wire key."""
    keys = {p["name"]: {r["key"] for r in p["rows"]} for p in pages}
    edges = []
    path = ROOT / "LeonidaMenu/src/mdsl_navigation.inc"
    for line in path.read_text(encoding="ascii").splitlines():
        if not line or line.startswith("/*"):
            continue
        match = re.fullmatch(r'MD_NAV\("([^"\\]+)", "([^"\\]+)"\)', line)
        if not match or match[1] == match[2] or match.groups() in edges:
            raise ValueError(f"invalid or duplicate navigation link: {line}")
        parent, target = match.groups()
        if parent in keys and target in keys and target not in keys[parent]:
            edges.append((parent, target))
    return edges


def unreachable(pages, *, wire_only=False):
    links = {p["name"]: [r["action"]["args"][0] for r in p["rows"] if r["action"]["op"] == "submenu"]
             for p in pages}
    if not wire_only:
        for parent, target in navigation(pages):
            links[parent].append(target)
    todo, seen = [pages[0]["name"]], set()
    while todo:
        page = todo.pop()
        if page not in seen:
            seen.add(page)
            todo.extend(links[page])
    return sorted(links.keys() - seen)


def unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate JSON field")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    inputs = parser.add_mutually_exclusive_group()
    inputs.add_argument("--rows", type=Path, default=ROOT / "data/parity/v0.7.1/rows.json")
    inputs.add_argument("--menu", type=Path, help="repack a reviewed menu.json instead of inferring rows")
    parser.add_argument("--pandamart", action="store_true", help="append the built-in test shop to plugin controls")
    parser.add_argument("--db", type=Path, help="also require offline native DB metadata to match")
    parser.add_argument("--out", type=Path, default=ROOT / "build/menudsl")
    parser.add_argument("--embed", type=Path, help="write C byte initializer for the built-in menu")
    args = parser.parse_args()
    try:
        data = json.loads((args.menu or args.rows).read_text(encoding="utf-8"), object_pairs_hook=unique)
        menu = data if args.menu else classify(data)
        if args.pandamart:
            plugins = next((p for p in menu["pages"] if p["name"] == pack.PLUGIN_PAGE), None)
            if args.menu or not plugins:
                raise ValueError("--pandamart needs release rows with a plugin page")
            for key, (when, descriptor) in pack.PANDAMART.items():
                plugins["rows"].append(dict(key=key, when=when, action=descriptor,
                                            evidence="built-in test shop"))
        blob = pack.encode(menu, args.db)
        counts = Counter(r["action"]["op"] for p in menu["pages"] for r in p["rows"])
        total = sum(counts.values())
        summary = dict(version=menu["version"], pages=len(menu["pages"]), rows=total, bytes=len(blob),
                       classified=total - counts["needs_new_action"], open=counts["needs_new_action"],
                       disabled=counts["disabled"], counts=dict(sorted(counts.items())),
                       wire_unreachable=unreachable(menu["pages"], wire_only=True),
                       navigation=navigation(menu["pages"]), unreachable=unreachable(menu["pages"]),
                       native_sources=["native_handlers.tsv"] + (["SQLite"] if args.db else []))
        args.out.mkdir(parents=True, exist_ok=True)
        if not args.menu:
            (args.out / "menu.json").write_text(json.dumps(menu, indent=2) + "\n", encoding="utf-8")
        (args.out / "menu.bin").write_bytes(blob)
        if args.embed:
            with args.embed.open("w", encoding="ascii", newline="\n") as stream:
                for i in range(0, len(blob), 16):
                    stream.write("".join(f"0x{b:02x}," for b in blob[i:i + 16]) + "\n")
        (args.out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(summary))
    except (OSError, ValueError, KeyError, TypeError, sqlite3.Error) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
