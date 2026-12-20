#!/usr/bin/env python3
"""Extract a half-metre bit window from PandaMart's measured FLOOR table."""

import argparse
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "ref/pandamart/shipwalkmap.rs"


def half_index(value):
    scaled = value * 2
    if not math.isfinite(scaled) or scaled != math.floor(scaled):
        raise ValueError("window bounds must be half-metre cell centres")
    return int(scaled)


def rust_round(value):
    return math.copysign(math.floor(abs(value) + 0.5), value)


def c_float(value):
    number = f"{value:g}"
    if "." not in number and "e" not in number:
        number += ".0"
    return number + "f"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--forward-min", type=float, default=-12)
    parser.add_argument("--forward-max", type=float, default=12)
    parser.add_argument("--right-min", type=float, default=-8)
    parser.add_argument("--right-max", type=float, default=12)
    args = parser.parse_args()
    source = SOURCE.read_text()
    first = int(re.search(r"FIRST_FORWARD:\s*i32\s*=\s*(-?\d+)", source).group(1))
    body = re.search(r"const FLOOR:\s*&\[u128\]\s*=\s*&\[(.*?)\];", source, re.S).group(1)
    floor = [int(value, 16) for value in re.findall(r"0x[0-9a-fA-F]+", body)]
    f0 = max(half_index(args.forward_min), first)
    f1 = min(half_index(args.forward_max), first + len(floor) - 1)
    b0 = max(half_index(args.right_min), -32)
    b1 = min(half_index(args.right_max), 95)
    if f0 > f1 or b0 > b1:
        parser.error("window does not intersect FLOOR")
    rows, bits = f1 - f0 + 1, b1 - b0 + 1
    words_per_row = (bits + 31) // 32
    mask = (1 << bits) - 1
    words = []
    lines = [f"FLOOR window, forward {f0/2:g}..{f1/2:g} m, right {b0/2:g}..{b1/2:g} m",
             "# is walkable, . is blocked. Columns increase to the right."]
    for forward_h in range(f0, f1 + 1):
        shifted = (floor[forward_h - first] >> (b0 + 32)) & mask
        words.extend((shifted >> (32 * k)) & 0xFFFFFFFF for k in range(words_per_row))
        lines.append(f"{forward_h/2:6g} " + "".join("#" if shifted & (1 << k) else "." for k in range(bits)))

    inc = ["/* PandaMart shipwalkmap.rs FLOOR. PandaMart is GPL/MIT mixed: check licence before redistributing.",
           " * Equality of this FLOOR frame with deck 14 is UNVERIFIED (design 3.4 [O]).",
           " * Bits increase toward right; u32 words have little-endian word order. */",
           "static const uint32_t window_words[] = {"]
    for i in range(0, len(words), words_per_row):
        inc.append("    " + ", ".join(f"UINT32_C(0x{v:08x})" for v in words[i:i + words_per_row]) + ",")
    inc.extend(["};", f"static const deck_grid_t window_grid = {{window_words, {rows}u, {bits}u, {words_per_row}u, {f0}, {b0}}};", ""])
    # These expectations are evaluated from the original u128 rows, without
    # consulting the shifted u32 output.
    def positions(lo, hi):
        evenly_spaced = {lo + (hi - lo) * k // 8 for k in range(9)}
        return sorted(evenly_spaced | {lo + 1, hi - 1, -2, -1, 0, 1, 2})

    samples = [(f / 2, b / 2) for f in positions(f0, f1) for b in positions(b0, b1)]
    samples += [(-0.25, -0.75), (-0.75, -0.25), (0.25, 0.75), (0.75, 0.25),
                (0, -0.75), (0, -0.625), (0, 1.25), (0, 1.125)]
    expect = ["/* Independent raw FLOOR samples using Rust half-away rounding. */"]
    counts = [0, 0]
    for f, r in samples:
        fh, bh = int(rust_round(f * 2)), int(rust_round(r * 2))
        if not (f0 <= fh <= f1 and b0 <= bh <= b1):
            continue
        valid = (floor[fh - first] >> (bh + 32)) & 1
        counts[valid] += 1
        expect.append(f"    {{{c_float(f)}, {c_float(r)}, {valid}}},")
    if min(counts) == 0 or sum(counts) < 30:
        raise ValueError("expectations need at least 30 points and both cell classes")
    (ROOT / "src/deck_floor_window.inc").write_text("\n".join(inc))
    (ROOT / "tools/window_ascii.txt").write_text("\n".join(lines) + "\n")

    (ROOT / "tests/floor_window_expect.inc").write_text("\n".join(expect) + "\n")
    print(f"window {rows} rows x {bits} bits, {sum(counts)} samples ({counts[1]} walkable, {counts[0]} blocked)")


if __name__ == "__main__":
    main()
