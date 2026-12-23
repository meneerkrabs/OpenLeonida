"""Conservative, page-scoped source evidence; not a C compiler or PS5 probe."""
import ast
import csv
import json
from pathlib import Path
import re

STRING = r'"(?:[^"\\]|\\.)*"'
CHAR = r"'(?:[^'\\\n]|\\.)*'"
TOKEN = re.compile(STRING + "|" + CHAR + r'|/\*.*?\*/|//[^\n]*', re.S)
ARRAY = re.compile(r"\bMenuItem\s+(\w+)\s*\[[^]]*\][^;={}]*=\s*\{(.*?)\}\s*;", re.S)
MACROS = {"ACT": "0", "CMD": "0", "SUB": "1", "LINK": "1", "TOG": "2",
          "TOGGLE": "2", "SLIDE": "3", "CHOICE": "4"}
ROW = re.compile(r"\{([^{}]*)\}|\b(" + "|".join(MACROS) + r")\((.*)\)", re.M)
GLOBAL = re.compile(r"\bg(?:_|[A-Z])\w*(?:\.\w+)?")
PENDING = re.compile(r"effect:\s*needs|request:|\bblocked\b|blocked_|not ported|unimplemented", re.I)
# A named integer the sources define once: #define NAME 41, or NAME = 41 inside an enum.
DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+([A-Z][A-Z0-9_]{3,})[ \t]+\(?[ \t]*([0-9]+)[ \t]*\)?[ \t]*$", re.M)
ENUM = re.compile(r"\benum[ \t]*\w*[ \t]*\{([^}]*)\}", re.S)
ENUM_VALUE = re.compile(r"\b([A-Z][A-Z0-9_]{3,})[ \t]*=[ \t]*([0-9]+)\b")
DISPATCH = re.compile(r"\b(?:case[ \t]+|action[ \t]*[!=]=[ \t]*)(\w+)")
# An item() function that hands out another table's row under the row's own label: `*item = kPostFx[alias];
# item->label = p->items[row].label;` after `case 7: alias = 6;`. Row 7 of the family table is then that row.
ALIAS_COPY = re.compile(r"\*\s*item\s*=\s*(k\w+)\s*\[\s*(\w+)\s*\]\s*;\s*"
                        r"\w+\s*->\s*label\s*=\s*\w+\s*->\s*items\s*\[\s*\w+\s*\]\s*\.\s*label\s*;")


def clean(text, keep_strings=False):
    def replace(token):
        value = token.group()
        if keep_strings and value.startswith('"'):
            return value
        return " " * len(value)  # offsets still point into the unmodified file
    return TOKEN.sub(replace, text)


def fields(match):
    """The menu uses positional, designated and simple label-first macro rows."""
    body, macro, args = match.groups()
    parts = [s.strip() for s in re.split(r',(?=(?:[^"]*"[^"]*")*[^"]*$)', args or body)]
    if macro:
        kind = MACROS[macro]
        row = dict(type=kind, label=parts[0])
        row[{"0": "action", "1": "page"}.get(kind, "value")] = parts[1]
        if macro == "CMD":  # menu_xml_slots.c: the command id alone is ambiguous
            row["arg"] = parts[2] if len(parts) == 3 else ""
        return row
    if body.lstrip().startswith("."):
        return {key.strip()[1:]: value.strip() for part in parts if "=" in part
                for key, value in [part.split("=", 1)]}
    return dict(zip(("type", "page", "action", "flags", "arg", "label", "value"), parts))


def rows(text, *, include_status=False, with_index=False):
    """Yield (table, key, row, pending, line); with_index appends the row's C index, headers included.
    The row dict itself stays free of bookkeeping keys: the MDSL generator compares row shapes."""
    # Some files put the status *above* each entry, others after the comma.
    source = clean(text, keep_strings=True)
    for table in ARRAY.finditer(source):
        previous = table.start(2)
        position = -1
        for match in ROW.finditer(source, table.start(2), table.end(2)):
            end = text.find("\n", match.end())
            end = len(text) if end < 0 else end
            notes = text[previous:match.start()] + text[match.end():end]
            previous = end
            position += 1
            row = fields(match)
            label = row.get("label", "")
            if row.get("type") == "6" or (not include_status and row.get("type") == "5"):
                continue
            if not re.fullmatch(STRING, label):
                continue
            # gen_tables emits byte strings in C octal, not Unicode escapes.
            if label.isascii():
                key = ast.literal_eval("b" + label).decode("utf-8")
            else:
                key = ast.literal_eval(label)
            found = table[1], key, row, bool(PENDING.search(notes)), text.count("\n", 0, match.start()) + 1
            yield found + (position,) if with_index else found


def registration(table, family, source, code):
    items = code["items.c"]
    if re.search(rf"\b{table}\b", items):
        return True
    if "kPages[" in items and re.search(rf"\{{\s*{table}\s*,", source["pages"]):
        return True
    # Dynamic page registries can live either in tables/menu_X.c or X_menu.c.
    module = code.get(family + "_menu.c", "")
    if not module or family + "_menu_item(" not in items:
        return False
    registry = re.compile(r"\b(k\w*Pages)\s*\[[^]]*\][^;={}]*=\s*\{(.*?)\}\s*;", re.S)
    return any(re.search(rf"\b{table}\b", reg[2]) and reg[1] in module
               for reg in registry.finditer(source[family] + module))


def constants(texts):
    """Names the sources define with exactly one integer value. A clash disables the name."""
    found, clash = {}, set()
    for text in texts:
        pairs = DEFINE.findall(text)
        pairs += [pair for block in ENUM.findall(text) for pair in ENUM_VALUE.findall(block)]
        for name, value in pairs:
            if name in found and found[name] != int(value):
                clash.add(name)
            found[name] = int(value)
    return {name: value for name, value in found.items() if name not in clash}


def dispatches(handler, action, known):
    """case N / case NAME / action == N / action != NAME in a handler, with NAME a defined alias of N."""
    for token in DISPATCH.findall(handler):
        if token == action or (action.isdigit() and known.get(token) == int(action)):
            return True
    return False


def every_row(text):
    """{table: [row, ...]} with every initializer, so positions are the C indices."""
    source = clean(text, keep_strings=True)
    found = {}
    for table in ARRAY.finditer(source):
        for match in ROW.finditer(source, table.start(2), table.end(2)):
            found.setdefault(table[1], []).append(fields(match))
    return found


def aliases(family, code):
    """{row index: (table, index)} for rows a family's item() function replaces with another table's row."""
    copy = ALIAS_COPY.search(code.get(family + "_menu.c", ""))
    if not copy:
        return {}
    table, name = copy[1], copy[2]
    return {int(row): (table, int(index)) for row, index in
            re.findall(r"\bcase\s+(\d+)\s*:\s*" + name + r"\s*=\s*(\d+)\s*;", code[family + "_menu.c"])}


def aliased(family, table, index, row, parsed, alias_map):
    """The row a family table shows at this index when its item() function copies another table's row here."""
    if table != "k" + family[:1].upper() + family[1:] or index not in alias_map:
        return row
    target, position = alias_map[index]
    rows_of = parsed.get(target, [])
    if position >= len(rows_of):
        return row
    return {**rows_of[position], "label": row.get("label", "")}


def evidence(row, pending, registered, family, code, readers, known=None):
    known = known or {}
    kind = row.get("type", "0")
    action = row.get("action", "0")
    pad = code["pad.c"]
    if "UNAVAILABLE" in action:
        return "missing", "unavailable action"
    if not registered:
        return "unknown", "no page registration found"
    if pending or kind == "MENU_ITEM_BROWSE":
        return "unknown", "pending effect or browse-only"
    if kind == "1":
        page = row.get("page", "0")
        if page != "0" and re.search(r"item\.type\s*==\s*1\b", pad):
            return "implemented", "submenu link: " + page
        return "unknown", "no navigation binding"
    if kind in ("2", "3", "4"):
        symbol = GLOBAL.search(row.get("value", ""))
        if not symbol or symbol[0] not in readers:
            return "unknown", "no state consumer found"
        if action == "0":
            return "implemented", f"{symbol[0]} in {readers[symbol[0]]}"
    if kind not in ("0", "4") or action == "0" or not re.fullmatch(r"\w+", action):
        return "unknown", "no static action"
    # Action numbers overlap between families. Only inspect the local handler
    # and the common pad dispatcher; never count arbitrary numeric literals.
    local = code.get(family + "_menu.c", "")
    effects = code.get(family + "_effects.c", "")
    if re.search(r"_effects_action\([^)]*\)\s*\{(?:\s*\(void\)\w+;)*\s*return 0;\s*\}", effects):
        return "unknown", "stub effect handler"
    # A row posted to the family's own queue reaches that handler on the next tick.
    if family + "_menu_action(" in pad or family + "_menu_enqueue(" in pad:
        for suffix, handler in (("menu", local), ("effects", effects)):
            if dispatches(handler, action, known):
                return "implemented", f"action {action} in {family}_{suffix}.c"
    if action in ("43", "50", "58") and family != "self":
        return "unknown", "shared action; pad fallback restricted to Self"
    dispatch = pad.partition("switch (item->action)")[2].split("\n}", 1)[0]
    if re.search(rf"\bcase\s+{action}\s*:(?!\s*(?:return;|sound_hash))", dispatch):
        return "implemented", f"action {action} in pad.c"
    return "unknown", "no matching action dispatch"


def worklist(root, code):
    """The separate v0.6 gate actually runs host cases. Use its blockers as a veto."""
    with (root / "tests/data/v06_rows.csv").open(encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    if not rows:
        raise ValueError("empty v0.6 worklist")
    veto = {}
    for row in rows:
        pair = row["table"], row["label"]
        if row["status"] != "ported":
            veto[pair] = "v0.6 worklist: " + row["status"]
            continue
        handler = re.escape(row["handler"])
        module = code.get(row["module"] + ".c", "")
        if not handler or not re.search(rf"\b{handler}\s*\([^;{{}}]*\)\s*\{{", module):
            veto[pair] = "v0.6 handler definition not found"
    return veto


def inline_rows(items, src):
    # get_item extends the main page and implements saved locations inline.
    for page, pattern in [("Main Menu", r"if\s*\(page == 0 && index >= .*?\n\s*\}"),
                          ("Saved locations", r"case 47:\s*\{.*?(?=\bcase \d+:|\Z)")]:
        block = re.search(pattern, items, re.S)
        if block:
            yield page, "items.c", block[0]
    for family, pages in [("community_favorites", ["Model favorites (XML)"]),
                          ("community_presets", ["Saved cars (XML files)", "Saved outfits (XML)"])]:
        if family + "_menu_item(" in items:
            path = src / (family + "_menu.c")
            content = clean(path.read_text(encoding="utf-8"), keep_strings=True)
            for page in pages:
                yield page, path.name, content


def inventory(root):
    pages = json.loads(Path(__file__).with_name("pages.json").read_text(encoding="utf-8"))
    src = root / "LeonidaMenu/src"
    items = ""
    code = {}
    readers = {}
    texts = []
    for path in sorted(src.iterdir()):
        if path.suffix not in (".c", ".inc", ".h"):
            continue
        raw_text = path.read_text(encoding="utf-8")
        content = clean(raw_text)
        texts.append(content)
        if path.suffix == ".h":
            continue  # headers only name the constants a dispatch may use
        code[path.name] = content
        if path.name == "items.c":
            items = clean(raw_text, keep_strings=True)
        if path.name.endswith("_menu.c") or path.name in ("settings.c", "globals.c", "items.c"):
            continue  # declarations, storage and serialization aren't proof
        for symbol in GLOBAL.findall(code[path.name]):
            readers.setdefault(symbol, path.name)
    if not {"items.c", "pad.c"} <= code.keys():
        raise ValueError("missing items.c or pad.c")
    paths = sorted(p for p in (src / "tables").glob("menu_*.*")
                   if p.suffix in (".c", ".inc") and p.name != "menu_objectdb.c")
    raw = {p.stem[5:]: p.read_text(encoding="utf-8") for p in paths}
    source = {name: clean(text) for name, text in raw.items()}
    if "pages" not in source:
        raise ValueError("missing menu_pages.c")
    veto = worklist(root, code)
    known = constants(texts)
    result = {}
    # The world page includes a multiline initializer macro from its header.
    if "WORLD_REST_ROOT_ROWS" in source["pages"]:
        header = src / "world_rest_menu.h"
        definition = re.search(r"^#define WORLD_REST_ROOT_ROWS\s+((?:.*\\\n)*.*)",
                               header.read_text(encoding="utf-8"), re.M)
        if definition:
            raw["pages"] += "\nMenuItem kWorld[] = {\n" + definition[1] + "\n};"
    parsed = {}
    for family in raw:
        for table, found in every_row(raw[family]).items():
            parsed.setdefault(table, []).extend(found)
    for path in paths:
        family = path.stem[5:]
        registered = {}
        alias_map = aliases(family, code)
        for table, key, row, pending, line, index in rows(raw[family], with_index=True):
            if table not in pages:
                continue
            if table not in registered:
                registered[table] = registration(table, family, source, code)
            if alias_map:
                row = aliased(family, table, index, row, parsed, alias_map)
            status, reason = evidence(row, pending, registered[table], family, code, readers, known)
            if status == "implemented" and (table, key) in veto:
                status, reason = "unknown", veto[table, key]
            page = pages[table]
            camera = code.get("camera_menu.c", "")
            if table == "kMisc" and key == "Post Effects Camera Menu" and "kMisc[0]" in camera:
                page = "View & Camera"
            if table == "kPostFx" and row.get("type") == "2" and "kPostFx[indices[row]]" in camera:
                page = "Screen Effects"
            location = f"tables/{path.name}:{line}"
            if table == "kWorld" and line > source[family].count("\n") + 1:
                location = "world_rest_menu.h:WORLD_REST_ROOT_ROWS"
            pair = page, key
            if pair not in result or status == "implemented":
                result[pair] = dict(status=status, reason=reason, table=table, location=location)

    for page, location, block in inline_rows(items, src):
        for match in ROW.finditer(block):
            row = fields(match)
            if row.get("type") not in ("0", "1") or not re.fullmatch(STRING, row.get("label", "")):
                continue
            status, reason = evidence(row, False, True, "pages", code, readers, known)
            result[page, ast.literal_eval(row["label"])] = dict(
                status=status, reason=reason, table="inline", location=location)
    if not result:
        raise ValueError("no mapped menu rows found")
    return result
