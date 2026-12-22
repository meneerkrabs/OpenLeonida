"""Portgen sidecar: exact release inventory, not additional MDSL wire opcodes."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.menudsl import generate as mdsl, pack  # type: ignore[import-not-found]
import actions
import c_menu
import check_parity as parity  # type: ignore[import-not-found]
import plan
import recipes


FINAL = "final-unresolved"
# Notices stop dispatch in the installed menu. They do not replace offline
# live-selection proofs, fixed routes or release-specific refusal decisions.
NOTICES = ("disabled", "view_only")
FALLBACKS = ("needs_new_action", *NOTICES)


def refusals(version):
    """Only exact reviewed pairs in this release can close a disabled decision."""
    folder = Path(__file__).with_name("reviews")
    path = next((p for p in folder.glob("v*.json") if p.stem == version), None)
    if path is None:
        return {}
    result = {}
    for code, pages in json.loads(path.read_bytes(), object_pairs_hook=mdsl.unique).items():
        for page, keys in pages.items():
            for key, reason in keys.items():
                pair = page, key
                if pair in result or not isinstance(reason, str) or not reason.strip():
                    raise ValueError(f"duplicate or empty refusal: {pair!r}")
                result[pair] = (code, reason)
    return result


def unresolved(code, reason):
    return dict(op="unresolved", enabled=False, code=code, reason=reason)


def fallback(dest, task, basis):
    route = task["action"]
    mode, reason = route["mode"], route["reason"]
    if basis == "ambiguous" and not route.get("selection"):
        return unresolved("ambiguous", "Multiple source records; need an exact owner/variant")
    script = recipes.emit(dest, task, basis)
    if script:
        return script
    if mode in ("auto", "display"):
        return dict(op="menu_dispatch", index=task["index"], **route)
    # The v0.7.1 changelog describes outcomes, not a live roster, settings
    # limits, or pickup ownership. Keep that evidence separate from authority.
    if mode == "parameterized":
        needed = {1: "submenu", 2: "toggle", 3: "slider", 4: "choice"}[route["type"]]
        if task["page"] == "Hunger & thirst":
            reason = "Missing hunger/thirst timers, HUD and damage consumer"
        return dict(unresolved(mode, reason), requires=needed)
    if mode == "new_action_type":
        if task["page"] == "Animations Menu":
            reason = "No backing animation catalogue or selection provider for this group"
        elif task["page"] == "Radio Menu":
            reason = "A config key alone does not establish a widget type or audio provider"
        elif task["page"] == "Bodyguard Menu":
            reason = "Guard-specific operation requires the live roster, selection and ownership checks"
        elif task["page"] == "Weapon Menu" and task["key"] == "Give as pickup":
            reason = "Missing selected weapon, ground placement and pickup ownership contract"
        elif task["page"] == "Hotkeys":
            reason = "Missing hotkey binding; the similarly named effect is not a shortcut"
        else:
            reason = f"No verified {route['family']} operation for this page/key"
    return unresolved(mode, reason)


def case(row):
    # Pin a case to the complete descriptor (including guards and arguments).
    data = json.dumps(row, sort_keys=True, separators=(",", ":")).encode()
    return dict(page=row["page"], key=row["key"], expect=row["action"]["op"],
                sha256=hashlib.sha256(data).hexdigest())


def coverage(version, rows, pages):
    kinds = Counter({FINAL: 0, "unresolved": 0})
    kinds.update(r["kind"] for r in rows)
    notices = Counter(r["mdsl_notice"]["op"] for r in rows if "mdsl_notice" in r)

    def counts(kind, field):
        # A display-only adapter has a mode but no callable handler.
        values = (r["action"][field] for r in rows if r["kind"] == kind)
        return dict(sorted(Counter(v for v in values if v is not None).items()))
    return {"schema": 1, "version": version, "rows": len(rows), "kinds": dict(sorted(kinds.items())),
            "mdsl_notices": dict(sorted(notices.items())),
            "mdsl_classified": kinds["mdsl"] + sum(notices.values()),
            "mdsl": counts("mdsl", "op"), "menu_dispatch": counts("menu_dispatch", "mode"),
            "handlers": counts("menu_dispatch", "handler"), "arguments": counts("menu_dispatch", "argument"),
            FINAL: counts(FINAL, "code"), "unresolved": counts("unresolved", "code"),
            "unreachable": mdsl.unreachable(pages)}


def summary(report):
    lines = ["", "### Full reference (not a runtime coverage claim)", "",
             f"{report['rows']} descriptors and row tests.", ""]
    for key in ("kinds", "mdsl", "mdsl_notices", "menu_dispatch", "handlers", "arguments", FINAL, "unresolved"):
        details = ", ".join(f"`{k}` {v}" for k, v in report[key].items())
        lines.append(f"- {key}: " + (details or "none"))
    return "\n".join(lines) + "\n"


def verify(dest, ref, pages):
    """Run one contract case per exact reference pair, including disabled rows."""
    def load(name):
        return json.loads((dest / name).read_bytes(), object_pairs_hook=mdsl.unique)

    definition = load("definition.json")
    rows = definition["rows"]
    tests = load("cases.json")
    source = plan.index(ref)
    actual = plan.index(definition)
    cases = plan.index({"rows": tests})
    if (definition["version"] != ref["version"] or definition["schema"] != 1
            or source.keys() != actual.keys() or source.keys() != cases.keys()):
        raise ValueError("descriptor/test inventory does not match the reference")
    reviewed = refusals(ref["version"])
    if {pair for pair, row in actual.items() if row["kind"] == FINAL} != reviewed.keys():
        raise ValueError("final-unresolved inventory differs from the release review")
    page_ids = {page["name"]: i for i, page in enumerate(pages)}
    shapes = {(p["name"], r["key"]): r for p in pages for r in p["rows"]}
    natives = pack.native_index(None)
    header = (dest / "menu_rows.h").read_text(encoding="ascii")
    slots = [line for line in header.splitlines() if line.startswith("    {") and ", PG_" in line]
    fallback_index = 0
    for pair, original in sorted(source.items()):
        row = actual[pair]
        if any(row.get(k) != v for k, v in original.items()) or cases[pair] != case(row):
            raise ValueError(f"reference or test mismatch: {pair!r}")
        desc, shape = row["action"], shapes[pair]
        notice = shape["action"]["op"] in NOTICES
        if ("mdsl_notice" in row) != notice or (notice and row["mdsl_notice"] != shape["action"]):
            raise ValueError(f"MDSL notice drift: {pair!r}")
        if shape["action"]["op"] not in FALLBACKS:
            if row["kind"] != "mdsl" or desc != shape["action"] or row["when"] != shape["when"]:
                raise ValueError(f"MDSL action drift: {pair!r}")
            pack.operands(desc, row["when"], page_ids, natives)
            continue
        index = fallback_index
        fallback_index += 1
        binding = desc if desc["op"] == "menu_dispatch" else dict(mode="disabled", source=None)
        slot = c_menu.initializer(dict(original, label=original.get("label", pair[1]), action=binding))
        if index >= len(slots) or slot != slots[index]:
            raise ValueError(f"missing dispatch slot: {pair!r}")
        if row["kind"] != desc["op"]:
            raise ValueError(f"inconsistent fallback: {pair!r}")
        elif desc["op"] in (FINAL, "unresolved"):
            if desc["op"] == FINAL and (desc["code"], desc["reason"]) != reviewed[pair]:
                raise ValueError(f"unreviewed refusal: {pair!r}")
            if desc["enabled"] is not False or not desc["reason"].strip() or not desc["code"]:
                raise ValueError(f"missing refusal: {pair!r}")
        elif desc["op"] == "menu_dispatch":
            if (desc["mode"] not in ("auto", "display") or desc["source"] is None
                    or desc["index"] != index):
                raise ValueError(f"unbound dispatch: {pair!r}")
        elif desc["op"] == "run_lua_script":
            if row["when"] != "scripts_enabled" or not desc["calls"]:
                raise ValueError(f"unguarded script: {pair!r}")
            recipes.verify_script(dest, shape["evidence"], pair[1], desc)
        else:
            raise ValueError(f"unknown fallback: {pair!r}")
    if fallback_index != len(slots):
        raise ValueError("unexpected dispatch slots")
    report = coverage(ref["version"], rows, pages)
    if report != load("coverage.json"):
        raise ValueError("incorrect coverage report")
    return report


def emit(dest, ref, evidence, compiler=None):
    dest.mkdir()
    pages = mdsl.classify(ref)["pages"]
    shapes = {(p["name"], r["key"]): r for p in pages for r in p["rows"]}
    source = plan.index(ref)
    if shapes.keys() != source.keys() or sum(len(p["rows"]) for p in pages) != len(source):
        raise ValueError("MDSL classification changed the release inventory")
    items = []
    for pair, row in sorted(source.items()):
        if shapes[pair]["action"]["op"] in FALLBACKS:
            items.append(dict(page=pair[0], key=pair[1], label=row.get("label", pair[1]),
                              basis=shapes[pair]["evidence"], placement=row["source"], config=row.get("config"),
                              status=evidence.get(pair, {}).get("status", "missing"),
                              test_name="test_fallback", acceptance=""))
    spec = dict(items=items)
    actions.bind(ROOT, spec)
    tasks = {(t["page"], t["key"]): t for t in items}
    reviewed = refusals(ref["version"])
    rows = []
    for pair, row in sorted(source.items()):
        shape = shapes[pair]
        if pair in tasks:
            task = tasks[pair]
            action = fallback(dest, task, shape["evidence"])
            if pair in reviewed:
                code, reason = reviewed[pair]
                if action["op"] != "unresolved" or action["code"] != code:
                    raise ValueError(f"stale refusal; review changed binding: {pair!r}")
                action = dict(action, op=FINAL, reason=reason)
            kind = action["op"]
            if kind != "menu_dispatch":
                task["action"] = dict(mode="disabled", source=None)
        else:
            kind, action = "mdsl", shape["action"]
        when = "scripts_enabled" if kind == "run_lua_script" else shape["when"]
        entry = dict(row, kind=kind, when=when, action=action, evidence=shape["evidence"])
        if shape["action"]["op"] in NOTICES:
            entry["mdsl_notice"] = shape["action"]
        rows.append(entry)
    recipes.compile_scripts(dest, compiler)
    c_menu.emit(dest, spec)
    report = coverage(ref["version"], rows, pages)
    parity.save(dest / "definition.json", dict(schema=1, version=ref["version"], rows=rows))
    parity.save(dest / "cases.json", [case(row) for row in rows])
    parity.save(dest / "coverage.json", report)
    return summary(verify(dest, ref, pages))
