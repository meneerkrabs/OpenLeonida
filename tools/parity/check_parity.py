#!/usr/bin/env python3
"""Report static menu evidence and enforce each release's reviewed baseline."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path

from import_reference import ROOT, version_tag
from menu_source import inventory

STATES = ("implemented", "missing", "unknown")


def save(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def counts(rows):
    totals = Counter(row["status"] for row in rows)
    return {state: totals[state] for state in STATES}


def page_stats(rows):
    totals = counts(rows)
    status = next((name for name, count in totals.items() if count == len(rows)), "unknown")
    return dict(status=status, **totals)


def pairs(groups):
    if not isinstance(groups, dict) or not groups:
        raise ValueError("empty or invalid baseline")
    result = set()
    for page, keys in groups.items():
        if not isinstance(keys, list) or not keys or not all(isinstance(k, str) for k in keys):
            raise ValueError("invalid baseline page")
        result.update((page, key) for key in keys)
    return result


def compare(data, index, translations, threshold, write):
    raw = (data / "rows.json").read_bytes()
    ref = json.loads(raw)
    if ref["schema"] != 1 or ref["version"] != data.name or not ref["rows"]:
        raise ValueError("wrong schema/version or empty rows")
    seen, groups, implemented = set(), defaultdict(list), defaultdict(list)
    results = []
    for row in ref["rows"]:
        page, key = row["page"], row["key"]
        if not all(isinstance(s, str) and s for s in (page, key, row["source"])) or (page, key) in seen:
            raise ValueError("invalid or duplicate page/key")
        seen.add((page, key))
        ev = index.get((page, key))
        if ev is None:
            reason = "no mapped actionable row"
            if key in translations:
                reason += "; TSV text is not a handler"
            ev = dict(status="missing", reason=reason)
        result = {**row, **ev}
        groups[page].append(result)
        results.append(result)
        if result["status"] == "implemented":
            implemented[page].append(key)

    placed = {k for p, k in seen}
    loose = set(ref["unplaced"])
    if (len(loose) != len(ref["unplaced"]) or loose & placed or
            len(placed | loose) != ref["key_count"]):
        raise ValueError("inconsistent language inventory")
    totals = counts(results)
    coverage = 100 * totals["implemented"] / len(results)
    errors, regressions, gains = [], [], []
    if coverage < threshold:
        errors.append(f"coverage below {threshold:g}%")
    digest = hashlib.sha256(raw).hexdigest()
    path = data / "baseline.json"
    if write:
        if not implemented or errors:
            raise ValueError("refusing empty or below-threshold baseline")
        save(path, dict(schema=1, version=data.name, rows_sha256=digest, implemented=implemented))
    elif not path.exists():
        errors.append("missing baseline.json")
    else:
        base = json.loads(path.read_bytes())
        required = pairs(base["implemented"])
        current = {(p, k) for p, keys in implemented.items() for k in keys}
        if base["schema"] != 1 or base["version"] != data.name or base["rows_sha256"] != digest:
            errors.append("baseline does not match reference")
        else:
            gains = [dict(page=p, key=k) for p, k in sorted(current - required)]
        lost = required - current
        regressions = [dict(page=p, key=k) for p, k in sorted(lost)]
        if lost:
            errors.append(f"{len(lost)} previously implemented pairs lost")

    # Unplaced language keys may be choices, fragments or messages. Keep all
    # of them visible for review without silently treating them as controls.
    candidates = defaultdict(list)
    for page, key in sorted(index):
        if key in loose:
            candidates[key].append(page)
    return dict(schema=1, version=data.name, rows_sha256=digest, key_count=ref["key_count"],
                totals=totals, coverage=coverage, threshold=threshold, errors=errors,
                regressions=regressions, gains=gains,
                pages={p: page_stats(rows) for p, rows in groups.items()},
                sources=dict(Counter(r["source"] for r in results)), rows=results,
                unplaced=sorted(loose), candidate_pages=candidates,
                unplaced_tsv=sorted(loose & translations))


def md(value):
    return value.replace("|", r"\|").replace("\n", " ").replace("\r", " ").replace("<", "&lt;")


def markdown(report):
    verdict = "FAIL" if report["errors"] else "PASS"
    totals = report["totals"]
    summary = [f"## Leonida {report['version']} — {verdict}", "",
               f"{len(report['rows'])} page/key pairs on {len(report['pages'])} pages: "
               f"**{totals['implemented']} implemented ({report['coverage']:.2f}%)**, "
               f"{totals['missing']} missing, {totals['unknown']} unknown.", "",
               f"{len(report['unplaced'])} of {report['key_count']} texts unplaced "
               f"({len(report['candidate_pages'])} possible page matches). "
               "Static C wiring only, not MDSL classification or PS5 verification. "
               "See artifacts for every pair.", ""]
    summary += ["- " + reason for reason in report["errors"]]
    summary += [f"- Lost: {md(r['page'])} / {md(r['key'])}" for r in report["regressions"][:15]]
    if report["gains"]:
        summary.append(f"- Newly wired since baseline: {len(report['gains'])} (not yet pinned)")
        summary += [f"- Gained: {md(r['page'])} / {md(r['key'])}" for r in report["gains"][:15]]
    summary += ["", "| Page | Status | Implemented | Missing | Unknown |", "|---|---|---:|---:|---:|"]
    for page, group in report["pages"].items():
        summary.append(f"| {md(page)} | {group['status']} | {group['implemented']} | "
                       f"{group['missing']} | {group['unknown']} |")
    details = ["", "| Page | English key | Basis | Status | Evidence |", "|---|---|---|---|---|"]
    for r in report["rows"]:
        evidence = r["reason"] + " " + r.get("location", "")
        details.append("| " + " | ".join(map(md, (r["page"], r["key"], r["source"], r["status"], evidence))) + " |")
    return "\n".join(summary) + "\n", "\n".join(summary + details) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--version", type=version_tag, help="default: every release")
    parser.add_argument("--min-coverage", type=float, default=0, help="percent, per release")
    parser.add_argument("--write-baseline", action="store_true", help="requires --version")
    args = parser.parse_args()
    if not 0 <= args.min_coverage <= 100:
        parser.error("--min-coverage must be 0..100")
    if args.write_baseline and not args.version:
        parser.error("choose one --version to write a baseline")
    data = args.root / "data/parity"
    out = args.root / "build/parity"
    versions = [data / args.version] if args.version else sorted(p for p in data.glob("*") if p.is_dir())
    if not versions:
        parser.error("no reference releases found")
    try:
        index = inventory(args.root)
        lines = (args.root / "tools/translations_en.tsv").read_text(encoding="utf-8").splitlines()
        translations = {line.split("\t")[2] for line in lines if not line.startswith("#") and line.count("\t") == 2}
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
    summaries, failed = [], False
    for folder in versions:
        dest = out / folder.name
        dest.mkdir(parents=True, exist_ok=True)
        try:
            if version_tag(folder.name) != folder.name:
                raise ValueError("expected a vX.Y.Z directory")
            report = compare(folder, index, translations, args.min_coverage, args.write_baseline)
            summary, details = markdown(report)
        except (OSError, ValueError, TypeError, KeyError, argparse.ArgumentTypeError) as error:
            report = dict(version=folder.name, errors=[str(error)])
            summary = details = f"## {md(folder.name)} — FAIL\n\n{md(str(error))}\n"
        save(dest / "report.json", report)
        (dest / "report.md").write_text(details, encoding="utf-8")
        summaries.append(summary)
        failed |= bool(report["errors"])
        print("\n".join(summary.splitlines()[:3]))
        for error in report["errors"]:
            print(error)
    (out / "summary.md").write_text("\n".join(summaries), encoding="utf-8")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
