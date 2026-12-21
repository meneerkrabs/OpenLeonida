"""Deterministic release comparisons. Neither translations nor C code define the targets."""
from collections import Counter, defaultdict
import hashlib
import html
import json
import re


KINDS = ("added", "changed", "removed")


def index(ref):
    rows = {}
    for row in ref["rows"]:
        pair = row["page"], row["key"]
        if pair in rows:
            raise ValueError("duplicate page/key")
        rows[pair] = row
    return rows


def delta(old, new):
    a, b = index(old), index(new)
    added, removed = b.keys() - a.keys(), a.keys() - b.keys()
    changed = {pair for pair in a.keys() & b.keys() if a[pair] != b[pair]}
    touched = added | changed | removed
    old_pages, new_pages = {p for p, k in a}, {p for p, k in b}
    old_labels = set(old["unplaced"]) | {k for p, k in a}
    new_labels = set(new["unplaced"]) | {k for p, k in b}
    return dict(schema=1, previous=old["version"], version=new["version"],
                pages=dict(added=sorted(new_pages - old_pages),
                           changed=sorted({p for p, k in touched} & old_pages & new_pages),
                           removed=sorted(old_pages - new_pages)),
                labels=dict(added=sorted(new_labels - old_labels),
                            changed=sorted({k for p, k in touched} & old_labels & new_labels),
                            removed=sorted(old_labels - new_labels)),
                rows=dict(added=[b[x] for x in sorted(added)],
                          changed=[dict(before=a[x], after=b[x]) for x in sorted(changed)],
                          removed=[a[x] for x in sorted(removed)]))


def code(value):
    return "<code>" + html.escape(json.dumps(value, ensure_ascii=False)) + "</code>"


def reports(diff, implemented, spec):
    lines = [f"## Portgen: {diff['previous']} → {diff['version']}", "",
             "| Inventory | Added | Changed | Removed |", "|---|---:|---:|---:|"]
    details = []
    for group in ("pages", "labels", "rows"):
        counts = [str(len(diff[group][kind])) for kind in KINDS]
        lines.append(f"| {group} | " + " | ".join(counts) + " |")
        for kind in KINDS:
            details.extend(["", f"### {group}: {kind}", ""])
            details.extend("- " + code(entry) for entry in diff[group][kind])
    counts = spec["dispatch"]
    lines += ["", "Changed = different placement or evidence; labels include non-controls.", "",
              f"{len(spec['items'])} row tasks, {len(spec['page_reviews'])} page reviews, "
              f"{len(spec['text_reviews'])} text reviews.", "",
              f"Dispatch: {counts.get('auto', 0)} automatic, {counts.get('display', 0)} display-only, "
              f"{counts.get('parameterized', 0)} parameterized, {counts.get('needs_binding', 0)} need binding, "
              f"{counts.get('blocked', 0)} blocked, {counts.get('new_action_type', 0)} need a new action type.", "",
              f"Baseline proposal: {implemented} statically wired pairs. Not console verification.", ""]
    return "\n".join(lines), "\n".join(lines + details) + "\n"


def task(kind, change, page, key, owner, acceptance):
    slug = re.sub("[^a-z0-9]+", "_", (page or key).lower()).strip("_")[:32]
    identity = json.dumps([kind, page, key]).encode("ascii")
    suffix = hashlib.sha256(identity).hexdigest()[:16]
    return dict(change=change, page=page, key=key, owner_module=owner,
                test_name=f"test_{kind}_{slug}_{suffix}", acceptance=acceptance)


def todo(diff, ref, evidence):
    modules = defaultdict(Counter)
    locations = {}
    for (page, key), ev in sorted(evidence.items()):
        module = "LeonidaMenu/src/" + ev["location"].split(":")[0]
        locations[page, key] = module
        modules[page][module] += 1

    def owner(page):
        if page in modules:
            return modules[page].most_common(1)[0][0]
        slug = re.sub("[^a-z0-9]+", "_", page.lower()).strip("_")[:48] or "pages"
        return f"LeonidaMenu/src/tables/menu_{slug}.c"

    items, pages, texts = [], [], []
    for kind in ("added", "changed"):
        for page in diff["pages"][kind]:
            pages.append(task("page", kind, page, None, owner(page),
                              "Verify navigation, membership and reviewed removals on this page."))
        for entry in diff["rows"][kind]:
            row = entry if kind == "added" else entry["after"]
            page, key = row["page"], row["key"]
            goal = "Assert the exact page/key, dispatch once and check the resulting state or child page."
            if "config" in row:
                goal += f" Check setting {row['config']!r} round-trip."
            item = task("row", kind, page, key, locations.get((page, key), owner(page)), goal)
            item.update(label=row.get("label", key), source=row["source"],
                        status=evidence.get((page, key), {}).get("status", "missing"))
            items.append(item)
        for key in sorted(set(diff["labels"][kind]) & set(ref["unplaced"])):
            texts.append(task("text", kind, None, key, "tools/parity/import_reference.py",
                              "Verify exact spelling and classify; annotate only with page evidence."))
    return dict(schema=1, previous=diff["previous"], version=diff["version"],
                items=items, page_reviews=pages, text_reviews=texts)


def checklist(spec):
    lines = [f"# Port checklist: {spec['version']}", ""]
    for section in ("items", "page_reviews", "text_reviews"):
        lines.extend([f"## {section} ({len(spec[section])})", ""])
        for t in spec[section]:
            subject = [v for v in (t["page"], t["key"]) if v is not None]
            lines.append(f"- [ ] {t['change']} {code(subject)} · `{t['owner_module']}` · "
                         f"`{t['test_name']}` · {html.escape(t['acceptance'])}")
            if "action" in t:
                a = t["action"]
                lines.append(f"  - #{t['index']} **{a['mode']}** {code(a)}")
        lines.append("")
    return "\n".join(lines)


def scaffold(items):
    lines = ['"""Copy selected tests out of build/ and replace each failure with a behavior assertion."""',
             "import unittest", "", "", "class ReleaseDelta(unittest.TestCase):", "    pass"]
    for item in items:
        goal = f"{item['page']} / {item['key']}: {item['acceptance']}"
        lines.extend(["", f"    def {item['test_name']}(self):", f"        self.fail({ascii(goal)})"])
    return "\n".join(lines) + '\n\n\nif __name__ == "__main__":\n    unittest.main()\n'