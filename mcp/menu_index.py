"""Read-only OpenLeonida menu catalog; entries and favorites never run actions.

Use ``load_menu_index().search(query, kind=..., limit=...)`` to get offline menu
paths. ``index.datasets`` distinguishes loaded sources from unavailable ones.
Store ``Favorites.to_json()`` in caller-owned storage and use ``from_json()``
and ``resolve(index)`` after rebuilding the index. No files are written here.
"""
from __future__ import annotations

import ast
from dataclasses import dataclass
from hashlib import sha256
import json
import math
from pathlib import Path
import re
from types import MappingProxyType
import unicodedata


KINDS = ("location", "vehicle", "outfit", "setting")


def _validate_id(entry_id):
    if not isinstance(entry_id, str):
        raise ValueError("a menu ID must be a string")
    kind, _, key = entry_id.partition(":")
    if kind not in KINDS or not re.fullmatch(r"[A-Za-z0-9_.-]+", key):
        raise ValueError(f"invalid menu ID: {entry_id!r}")


def _normalize(text):
    text = unicodedata.normalize("NFKD", text.casefold())
    text = "".join(c for c in text if not unicodedata.combining(c))
    return " ".join(re.findall(r"[^\W_]+", text))


@dataclass(frozen=True)
class MenuEntry:
    """An offline label and its menu path (including the label as the leaf)."""

    kind: str
    key: str
    label: str
    path: tuple[str, ...]

    @property
    def id(self):
        return f"{self.kind}:{self.key}"


@dataclass(frozen=True)
class DatasetStatus:
    """A None count means unavailable, rather than a verified empty catalog."""

    count: int | None
    reason: str = ""


class MenuIndex:
    def __init__(self, entries, *, datasets=None):
        self._by_id = {}
        self.datasets = MappingProxyType(dict(datasets or {}))
        records = []
        for entry in entries:
            _validate_id(entry.id)
            if entry.id in self._by_id:
                raise ValueError(f"duplicate menu ID: {entry.id}")
            self._by_id[entry.id] = entry
            label = _normalize(entry.label)
            path = _normalize(" ".join(entry.path[:-1]))
            records.append((label, path, entry.id, entry))
        self._records = tuple(sorted(records))

    def get(self, entry_id):
        """Resolve an ID without interpreting it as an action."""
        return self._by_id.get(entry_id)

    def search(self, query="", *, kind=None, limit=None):
        """Rank exact label, label prefix, label tokens/substring, then path matches."""
        if kind is not None and kind not in KINDS:
            raise ValueError(f"unknown menu kind: {kind}")
        if limit is not None and (type(limit) is not int or limit < 0):
            raise ValueError("limit must be a nonnegative integer or None")
        query = _normalize(query)
        terms = query.split()
        matches = []
        for label, path, entry_id, entry in self._records:
            if kind is not None and entry.kind != kind:
                continue
            if not query or query == label:
                rank = 0
            elif label.startswith(query):
                rank = 1
            elif all(term in label.split() for term in terms):
                rank = 2
            elif all(term in label for term in terms):
                rank = 3
            elif all(term in label or term in path for term in terms):
                rank = 4
            else:
                continue
            matches.append((rank, label, path, entry_id, entry))
        return tuple(match[-1] for match in sorted(matches)[:limit])


@dataclass(frozen=True)
class Favorites:
    """An ordered, portable list of IDs; the caller owns storage of the JSON."""

    ids: tuple[str, ...] = ()

    def __post_init__(self):
        ids = tuple(self.ids)
        for entry_id in ids:
            _validate_id(entry_id)
        if len(set(ids)) != len(ids):
            raise ValueError("duplicate favorite ID")
        object.__setattr__(self, "ids", ids)

    def add(self, entry_id):
        return self if entry_id in self.ids else Favorites((*self.ids, entry_id))

    def remove(self, entry_id):
        return Favorites(tuple(i for i in self.ids if i != entry_id))

    def resolve(self, index):
        """Return entries in favorite order, using None for temporarily missing IDs."""
        return tuple(index.get(entry_id) for entry_id in self.ids)

    def to_json(self):
        return json.dumps({"version": 1, "ids": self.ids}, separators=(",", ":"))

    @classmethod
    def from_json(cls, text):
        payload = json.loads(text)
        if (not isinstance(payload, dict) or set(payload) != {"version", "ids"}
                or type(payload["version"]) is not int or payload["version"] != 1
                or not isinstance(payload["ids"], list)):
            raise ValueError("expected a version 1 favorites document with an ids array")
        return cls(tuple(payload["ids"]))


# Parse the checked-in, generated initializer format, not arbitrary preprocessed C.
_STRING = r'"(?:\\.|[^"\\\n])*"'
_STRING_OR_COMMENT = re.compile(rf'({_STRING})|/\*.*?\*/|//[^\n]*', re.S)
_POSITIONAL_ITEM = re.compile(rf'\s*(\d+),\s*(\d+|[A-Z_][A-Z_0-9]*),\s*(\d+),\s*\d+,\s*-?\d+,\s*({_STRING})\s*,')


def _initializer(source, symbol, start, end):
    header = re.search(rf"^const [^\n=]+\b{symbol}\[(\d+)\][^\n=]*=\s*{start}", source, re.M)
    if not header:
        raise ValueError(f"missing initializer {symbol}")
    tail = source[header.end():]
    closing = re.search(end, tail, re.M)
    if not closing:
        raise ValueError(f"unterminated initializer {symbol}")
    clean = _STRING_OR_COMMENT.sub(lambda m: m[1] or " ", tail[:closing.start()])
    return int(header[1]), clean


def _rows(source, symbol):
    count, text = _initializer(source, symbol, r"\{", r"^\};")
    # Do not silently drop malformed rows or accidentally consume the next table.
    row_pattern = re.compile(rf"\s*\{{((?:{_STRING}|[^{{}}\"])+)\}}\s*,?")
    rows = []
    pos = 0
    while match := row_pattern.match(text, pos):
        rows.append(match[1])
        pos = match.end()
    if len(rows) != count or text[pos:].strip():
        raise ValueError(f"{symbol}: could not read all {count} declared rows")
    return rows


def _bytes(literal):
    if not re.fullmatch(r'"(?:\\(?:[0-7]{3}|["\\])|[^"\\\n])*"', literal):
        raise ValueError("unsupported C string escape")
    return ast.literal_eval("b" + literal)


def _text_blob(source, symbol):
    count, text = _initializer(source, symbol, "", r";\s*$")
    literals = re.findall(_STRING, text)
    if not literals or re.sub(_STRING, "", text).strip():
        raise ValueError(f"{symbol}: unsupported text initializer")
    blob = b"".join(_bytes(literal) for literal in literals)
    # C adds a final NUL if it fits. The generated arrays usually size it out.
    if len(blob) + 1 == count:
        blob += b"\0"
    if len(blob) != count:
        raise ValueError(f"{symbol}: string data length does not match declaration")

    def label(offset):
        if offset >= len(blob) or (offset and blob[offset - 1] != 0):
            raise ValueError(f"{symbol}: invalid string offset {offset}")
        end = blob.find(b"\0", offset)
        if end <= offset:
            raise ValueError(f"{symbol}: empty or unterminated string at {offset}")
        return blob[offset:end].decode("utf-8")

    return label


def _uint(token):
    if not re.fullmatch(r"(?:0[xX][0-9a-fA-F]+|0|[1-9][0-9]*)[uU]?", token):
        raise ValueError(f"unsupported unsigned integer {token!r}")
    value = int(token.rstrip("uU"), 0)
    if value > 0xffffffff:
        raise ValueError(f"unsigned integer out of range: {token!r}")
    return value


def _float_key(token):
    if not re.fullmatch(r"[+-]?0[xX][0-9a-fA-F]+(?:\.[0-9a-fA-F]*)?[pP][+-]?\d+[fF]", token):
        raise ValueError(f"unsupported coordinate {token!r}")
    value = float.fromhex(token[:-1])
    if not math.isfinite(value):
        raise ValueError(f"nonfinite coordinate {token!r}")
    return value.hex()


def _fields(source, symbol, arity):
    for row in _rows(source, symbol):
        values = tuple(field.strip() for field in row.split(","))
        if len(values) != arity:
            raise ValueError(f"{symbol}: expected {arity} fields per row")
        yield values


def _numbers(source, symbol, arity):
    return [tuple(map(_uint, row)) for row in _fields(source, symbol, arity)]


def _categorize(rows, categories):
    """Verify category ranges exhaust the catalog without overlaps or gaps."""
    seen = set()
    for first, count, label in categories:
        if first + count > len(rows):
            raise ValueError(f"out-of-bounds category {label!r}")
        for i in range(first, first + count):
            if i in seen:
                raise ValueError(f"overlapping category {label!r}")
            seen.add(i)
            yield label, rows[i]
    if len(seen) != len(rows):
        raise ValueError("category ranges do not cover the catalog")


def _designated_item(row):
    """A hand written MenuItem with designated initializers; _rows() hands over the text between the braces
    (for example `.type = 1, .page = 12, .arg = 1, .label = "Places"`)."""
    fields = dict(re.findall(r"\.(type|page|arg|action|label)\s*=\s*(" + _STRING + r"|-?\d+|[A-Z_][A-Z_0-9]*)", row))
    if "type" not in fields or "label" not in fields:
        raise ValueError("designated MenuItem without type or label")
    page = fields.get("page", "0")
    label = fields["label"]
    item_type = int(fields["type"])
    arg = int(fields.get("arg", fields.get("action", "0")))
    return item_type, int(page) if page.isdecimal() else page, arg, _bytes(label).decode("utf-8")


def _positional_item(row):
    if row.lstrip().startswith("."):
        return _designated_item(row)
    match = _POSITIONAL_ITEM.match(row)
    if not match:
        raise ValueError("unsupported positional MenuItem")
    page = match[2]
    return int(match[1]), int(page) if page.isdecimal() else page, int(match[3]), _bytes(match[4]).decode("utf-8")


def _link(source, symbol, destination):
    matches = []
    for row in _rows(source, symbol):
        row_type, page, _, title = _positional_item(row)
        if row_type == 1 and page == destination:
            matches.append(title)
    if len(matches) != 1:
        raise ValueError(f"{symbol}: expected one link to page {destination}")
    return matches[0]


def _settings(pages, settings):
    registered = [(i, m[1]) for i, row in enumerate(_rows(pages, "kPages"))
                  if (m := re.fullmatch(r"\s*kSettings,\s*(\d+)u\s*", row))]
    rows = _rows(settings, "kSettings")
    if len(registered) != 1 or int(registered[0][1]) != len(rows):
        raise ValueError("kSettings: declared and registered rows do not agree")
    heading = _link(pages, "kMain", registered[0][0])
    for index, row in enumerate(rows):
        binding = re.search(r"&\s*(g_\w+)", row)
        if row.lstrip().startswith("."):
            match = re.search(rf"\.label\s*=\s*({_STRING})", row)
            if not match:
                raise ValueError("kSettings: missing designated label")
            label = _bytes(match[1]).decode("utf-8")
            item_type, action = -1, 0
        else:
            item_type, _, action, label = _positional_item(row)
        if item_type == 0 and action:
            key = f"action-{action}"
        elif binding:
            key = binding[1]
        else:
            raise ValueError(f"kSettings: no stable key for {label!r}")
        # The open Settings page serves rows 0..2 and the last row of kSettings with two submenu links
        # in between (items.c get_item, settings_hotkeys_menu.c); rows 3..n-2 moved to the Layout page.
        path = ("Main", heading, "Layout", label) if 3 <= index < len(rows) - 1 else ("Main", heading, label)
        yield MenuEntry("setting", key, label, path)
    for label in ("Layout", "Hotkeys"):
        yield MenuEntry("setting", f"link-{label}", label, ("Main", heading, label))


def _locations(pages, decoded, *, secrets=False):
    group = "Secrets" if secrets else "Places"
    prefix = "kSecret" if secrets else "kPlace"
    teleport = _link(pages, "kMain", 11)
    heading = _link(pages, "kTeleport", 14 if secrets else 12)
    text = _text_blob(decoded, prefix + "Text")
    rows = list(_fields(decoded, "k" + group, 8))
    categories = ((first, count, text(offset))
                  for offset, first, count, _ in _numbers(decoded, prefix + "Cats", 4))
    for category, row in _categorize(rows, categories):
        coords = tuple(map(_float_key, row[:4]))
        offset, name_hash, second_hash, _ = map(_uint, row[4:])
        label = text(offset)
        # Some paths share coordinates and hashes; some Secrets share a spot
        # but are different objects. Include source labels to distinguish them.
        # Indices, text offsets and rendered/live labels are deliberately excluded.
        identity = (group, category, label, coords, name_hash, second_hash)
        key = sha256(json.dumps(identity, separators=(",", ":")).encode("ascii")).hexdigest()
        yield MenuEntry("location", key, label, ("Main", teleport, heading, category, label))


def _secrets(pages, decoded):
    return _locations(pages, decoded, secrets=True)


def _vehicles(pages, decoded):
    root = ("Main", _link(pages, "kMain", 37), _link(pages, "kVehicle", 38))
    text = _text_blob(decoded, "kVehText")
    rows = _numbers(decoded, "kVeh", 5)
    categories = ((first, count, text(offset))
                  for first, count, offset in _numbers(decoded, "kVehClass", 3))
    for category, (_, _, vehicle_hash, _, offset) in _categorize(rows, categories):
        label = text(offset) if offset else f"Vehicle 0x{vehicle_hash:08X}"
        yield MenuEntry("vehicle", f"{vehicle_hash:08x}", label, (*root, category, label))


def _outfits(pages, decoded):
    # The Ready outfits link is fixed in items.c, whereas its membership is live.
    root = ("Main", _link(pages, "kMain", 19), _link(pages, "kPlayer", 22), "Ready outfits")
    text = _text_blob(decoded, "kOutfitNameText")
    for outfit_hash, _, offset, _ in _numbers(decoded, "kOutfitNames", 4):
        label = text(offset)
        yield MenuEntry("outfit", f"{outfit_hash:08x}", label, (*root, label))


def load_menu_index(repo_root=None):
    """Load compiled-in fallback labels, never localized or live inventory.

    Location IDs survive source reorderings but may change if a source label,
    category, or destination changes: the tables do not carry a unique row ID.
    Vehicle and outfit IDs use the catalog hashes; Settings use bindings or
    action identifiers, not displayed labels or row indices.
    """
    root = Path(repo_root) if repo_root is not None else Path(__file__).resolve().parents[1]
    tables = root / "LeonidaMenu" / "src" / "tables"
    sources = {}

    def source(name):
        if name not in sources:
            try:
                sources[name] = (tables / name).read_text(encoding="utf-8")
            except (OSError, UnicodeError) as exc:
                sources[name] = ValueError(f"cannot read {name}: {exc}")
        text = sources[name]
        if isinstance(text, ValueError):
            raise text
        return text

    entries = []
    datasets = {name: DatasetStatus(None, reason) for name, reason in (
        ("saved_locations", "requires runtime save data"),
        ("live_map_locations", "requires the runtime map blip pool"),
        ("live_vehicle_labels", "requires runtime labels; offline vehicles without names use their hash"),
        ("live_outfits", "requires the runtime character outfit list; offline data is a name lookup only"),
    )}

    def add(name, loader, *files):
        try:
            rows = tuple(loader(*(source(file) for file in files)))
            MenuIndex(rows)  # Reject inconsistent IDs before accepting a dataset.
        except (ValueError, SyntaxError, OverflowError) as exc:
            datasets[name] = DatasetStatus(None, str(exc))
        else:
            entries.extend(rows)
            datasets[name] = DatasetStatus(len(rows))

    for name, loader in (("places", _locations), ("secrets", _secrets),
                         ("vehicle_spawn", _vehicles), ("outfit_names", _outfits)):
        add(name, loader, "menu_pages.c", "decoded.c")
    add("settings", _settings, "menu_pages.c", "menu_settings.c")
    return MenuIndex(entries, datasets=datasets)
