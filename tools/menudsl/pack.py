"""MDSL v1: little-endian records, scalar operands, external translations."""
from contextlib import closing
from pathlib import Path
import re
import sqlite3
import struct

OPS = ("needs_new_action", "submenu", "toggle", "slider", "choice", "teleport",
       "spawn", "set_stat", "give_weapon", "native_call", "run_script", "weather",
       "notify", "interior", "owner_action", "owner_link", "owner_browser", "owner_status",
       "disabled", "view_only")
WHEN = ("always", "on_foot", "in_vehicle", "scripts_enabled")
# Inclusive bounds for single-argument primitives.
RANGES = {"teleport": (0, 5), "spawn": (0, 75), "set_stat": (0, 0), "give_weapon": (0, 1),
          "run_script": (0, 4), "weather": (0, 13), "notify": (1, 10)}
CLOCK = "0x04D21127C5AD3A60"
CLEAR = "0xECE1B51627A201A3"
NATIVES = {CLOCK: ("CLOCK", "SET_CLOCK_TIME", 4), CLEAR: ("MISC", "CLEAR_WEATHER_TYPE_PERSIST", 0)}
ROOT = Path(__file__).resolve().parents[2]
MAX_BYTES = 65536

# Extension rows are not imported parity pairs. Start an exact built-in, not
# a path from the blob; the adjacent text row has no dispatchable opcode.
PLUGIN_PAGE = "Lua/Luau Plugins Menu"
PANDAMART = {
    "PandaMart (test)": ("scripts_enabled", {"op": "run_script", "args": [0]}),
    "PandaMart status": ("always", {"op": "owner_status", "args": []}),
}


def owner_routes():
    """Share the compiled, reviewed identities. C resolves symbolic constants."""
    routes, notices = {}, {}
    path = ROOT / "LeonidaMenu/src/mdsl_routes.inc"
    for line in path.read_text(encoding="ascii").splitlines():
        if not line or line.startswith(("/*", " *")):
            continue
        match = re.fullmatch(r'MD_(ACTION|LINK|ANCHOR)\((\w+), "([^"\\]+)", "([^"\\]+)", '
                             r'\d+, (\w+), (\w+)(?:, (\w+))?(?:, "([^"\\]+)")?\)', line)
        if not match or (match[1] != "LINK") != bool(match[7]) or (match[1] == "ANCHOR") != bool(match[8]):
            raise ValueError(f"unexpected owner route: {line}")
        kind, table, page, key, code, arg, adapter, label = match.groups()
        if (page, key) in routes:
            raise ValueError(f"duplicate owner route: {line}")
        if kind == "ANCHOR":
            if adapter == "NOTICE":
                notices[page, key] = label
                label, adapter = key, "STATUS"
            kind = adapter if adapter in ("BROWSER", "STATUS", "TOGGLE") else "ACTION"
        op = "toggle" if kind == "TOGGLE" else "owner_" + kind.lower()
        routes[page, key] = (op, table, code, arg, label)
    return routes, notices


def notices():
    """The opcode is serialized; its explanation belongs to the compiled menu."""
    result, refusals = {}, {}
    path = ROOT / "LeonidaMenu/src/mdsl_notices.inc"
    for line in path.read_text(encoding="ascii").splitlines():
        if not line or line.startswith("/*"):
            continue
        match = re.fullmatch(r'MD_NOTICE\((DISABLED|VIEW_ONLY), "([^"\\]+)", "([^"\\]+)", "([^"\\]+)"\)', line)
        if not match:
            refusal = re.fullmatch(r'MD_REFUSAL\("([^"\\]+)", "([^"\\]+)", "(\w+|no table match)", "([^"\\]+)"\)', line)
            if not refusal or not refusal[4].strip() or (refusal[1], refusal[2]) in result:
                raise ValueError(f"invalid or duplicate refusal: {line}")
            page, key, evidence, reason = refusal.groups()
            result[page, key] = ("disabled", reason)
            refusals[page, key] = evidence
            continue
        if not match[4].strip() or (match[2], match[3]) in result:
            raise ValueError(f"invalid or duplicate notice: {line}")
        result[match[2], match[3]] = (match[1].lower(), match[4])
    return result, refusals


OWNERS, STATUS_TEXT = owner_routes()
NOTICES, REFUSALS = notices()
if OWNERS.keys() & NOTICES.keys():
    raise ValueError("a notice cannot be an owner route")


def native_index(db):
    """Only approved hashes; no handlers, fuzzy name matches or ABI inference."""
    with (ROOT / "tools/game/native_handlers.tsv").open(encoding="utf-8") as source:
        known = {line.split("\t")[1] for line in source if "\t" in line}
    if not NATIVES.keys() <= known:
        raise ValueError("missing reviewed native in native_handlers.tsv")
    if db is None:
        return NATIVES
    index = {}
    with closing(sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True)) as conn:
        for key, metadata in NATIVES.items():
            matches = conn.execute("SELECT ns, name, nparams FROM natives WHERE hash=? COLLATE NOCASE",
                                   (key,)).fetchall()
            if matches != [metadata]:
                raise ValueError(f"native metadata mismatch for {key} {metadata[1]}")
            index[key] = matches[0]
    return index


def operands(action, when, pages, natives):
    op, args = action["op"], action["args"]
    if op not in OPS or not isinstance(args, list):
        raise ValueError("invalid descriptor")
    fields = {"op", "args"}
    if op == "native_call":
        fields.add("hash")
    if op in ("disabled", "view_only"):
        fields.add("reason")
        if not isinstance(action.get("reason"), str) or not action["reason"].strip():
            raise ValueError("missing notice reason")
    if set(action) != fields:
        raise ValueError(f"unexpected fields for {op}")
    if op == "submenu":
        if len(args) != 1 or args[0] not in pages:
            raise ValueError("unknown submenu target")
        return [pages[args[0]]]
    if any(type(n) is not int or not 0 <= n <= 0xffffffff for n in args):
        raise ValueError("expected unsigned scalar arguments")
    if op == "native_call":
        key = action["hash"]
        if key not in natives or len(args) != natives[key][2]:
            raise ValueError("unapproved native or wrong arity")
        if key == CLOCK and any(n > top for n, top in zip(args, (23, 59, 59, 0))):
            raise ValueError("invalid clock time or event flag")
        value = int(key, 16)
        return [value & 0xffffffff, value >> 32, *args]
    if op == "run_script" and when != "scripts_enabled":
        raise ValueError("scripts_enabled required")
    if op == "interior":
        if (len(args) != 2 or args[0] > 1 or
                (args[1] != 255 and args[1] > (11, 7)[args[0]])):
            raise ValueError("invalid interior catalogue or item")
    elif op in RANGES:
        low, high = RANGES[op]
        if len(args) != 1 or not low <= args[0] <= high:
            raise ValueError(f"invalid argument for {op}")
    elif args:
        raise ValueError(f"unexpected arguments for {op}")
    return args


def encode(menu, db=None):
    if (set(menu) != {"schema", "version", "pages"} or type(menu["schema"]) is not int or
            menu["schema"] != 1 or not isinstance(menu["version"], str) or not menu["version"] or
            not isinstance(menu["pages"], list) or not 1 <= len(menu["pages"]) <= 256):
        raise ValueError("bad schema, version or page count")
    natives = native_index(db)
    pages = {p["name"]: i for i, p in enumerate(menu["pages"])}
    if len(pages) != len(menu["pages"]):
        raise ValueError("duplicate page")
    page_table, rows, words, strings = (bytearray() for _ in range(4))
    offsets = {}

    def intern(s):
        if not isinstance(s, str) or not 1 <= len(s) <= 120 or not s.isascii() or not s.isprintable():
            raise ValueError(f"invalid English key or config: {s!r}")
        if s not in offsets:
            offsets[s] = len(strings)
            strings.extend(s.encode("ascii") + b"\0")
            if len(strings) > MAX_BYTES:
                raise ValueError("string pool exceeds size limit")
        return offsets[s]

    count = 0
    for page in menu["pages"]:
        if set(page) != {"name", "rows"} or not isinstance(page["rows"], list):
            raise ValueError("invalid page fields")
        size = len(page["rows"])
        if not size or count + size > 2048:
            raise ValueError("empty page or too many rows")
        page_table.extend(struct.pack("<HHH", intern(page["name"]), count, size))
        seen = set()
        for row in page["rows"]:
            if "notice" in row and (row["action"]["op"] != "owner_status" or
                                    row["notice"] != STATUS_TEXT.get((page["name"], row["key"])) or not row["notice"]):
                raise ValueError("unapproved status notice")
            if set(row) - {"key", "config", "when", "action", "evidence", "notice"}:
                raise ValueError("unexpected row field")
            key = intern(row["key"])
            if key in seen:
                raise ValueError(f"duplicate key in {page['name']}: {row['key']}")
            seen.add(key)
            config = intern(row["config"]) if "config" in row else 0xffff
            action, when = row["action"], row["when"]
            if page["name"] == PLUGIN_PAGE and row["key"] in PANDAMART:
                if (when, action) != PANDAMART[row["key"]] or "config" in row:
                    raise ValueError("unapproved PandaMart descriptor")
            elif action["op"] in ("owner_action", "owner_link", "owner_browser", "owner_status"):
                route = OWNERS.get((page["name"], row["key"]))
                if not route or route[0] != action["op"]:
                    raise ValueError("unapproved owner route")
            if action["op"] in ("disabled", "view_only"):
                if NOTICES.get((page["name"], row["key"])) != (action["op"], action.get("reason")):
                    raise ValueError("unapproved notice")
            argv = operands(action, when, pages, natives)
            opcode = OPS.index(action["op"])
            rows.extend(struct.pack("<HHHBBBB", key, config, len(words) // 4, opcode,
                                    WHEN.index(when), len(argv), 0))
            for value in argv:
                words.extend(struct.pack("<I", value))
        count += size
    total = 16 + len(page_table) + len(rows) + len(words) + len(strings)
    if total > MAX_BYTES:
        raise ValueError(f"menu size {total} exceeds {MAX_BYTES}")
    header = struct.pack("<4sHHHHI", b"MDSL", 1, len(pages), count, len(words) // 4, total)
    return header + page_table + rows + words + strings
