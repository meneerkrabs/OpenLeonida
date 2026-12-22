"""Check the SKU crosswalk against a saved Markdown extract, without network I/O."""

import argparse
import csv
from itertools import zip_longest
from pathlib import Path


def price_lists(text):
    section = None
    for line in text.splitlines():
        if line.startswith(("Price list: ", "Rate card: ")):
            section = line.split(": ", 1)[1].split(",", 1)[0]
        elif section and line.startswith("|"):
            item, price = (s.strip() for s in line.strip("|").split("|"))
            if item.strip("-: "):
                yield [section, item, price]
        elif line.strip():
            section = None


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("markdown", type=Path)
    args = parser.parse_args()
    rows = list(price_lists(args.markdown.read_text(encoding="utf-8")))
    with Path(__file__).with_name("page_prices.tsv").open(encoding="utf-8") as f:
        crosswalk = csv.reader(f, delimiter="\t")
        next(crosswalk)
        for n, (found, expected) in enumerate(zip_longest(rows, (r[:3] for r in crosswalk)), 1):
            if found != expected:
                raise SystemExit(f"price row {n}: found {found!r}, expected {expected!r}")
    print(f"{len(rows)} rows, {sum(p.startswith('$') for _, _, p in rows)} numeric, "
          f"{sum(i.count('$') + p.count('$') for _, i, p in rows)} dollar amounts")
