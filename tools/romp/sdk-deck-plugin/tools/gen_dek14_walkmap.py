"""Generate the deck 14 walk map from our OpenLeonida measurement."""

import argparse
import hashlib
import json
import re
import sys
from decimal import Decimal, InvalidOperation
from fractions import Fraction
from math import ceil, floor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
QUARTER = Fraction(1, 4)


def decimal_arg(value):
    try:
        number = Decimal(value)
    except InvalidOperation:
        raise argparse.ArgumentTypeError("expected a decimal number")
    if not number.is_finite():
        raise argparse.ArgumentTypeError("expected a finite number")
    return number


def half_index(value):
    scaled = 2 * Fraction(decimal_arg(value))
    if scaled.denominator != 1:
        raise argparse.ArgumentTypeError("window bounds must be half-metre multiples")
    return int(scaled)


def grid_index(metres):
    """Match the C API at ties, including negative quarter metres."""
    index = int(2 * abs(metres) + Fraction(1, 2))
    return -index if metres < 0 else index


def read_measurement(raw):
    # Decimal preserves the input literals. All geometry uses exact fractions.
    data = json.loads(raw, parse_float=Decimal, parse_int=Decimal, parse_constant=Decimal)
    xyz = data.get("xyz") if isinstance(data, dict) else None
    if not isinstance(xyz, list) or not xyz or any(
            not isinstance(p, list) or len(p) != 3 or
            not all(isinstance(v, Decimal) and v.is_finite() for v in p) for p in xyz):
        raise ValueError("xyz must be a non-empty list of triples of finite numbers")
    heights = [Fraction(p[2]) for p in xyz]
    if max(heights) - min(heights) > Fraction(1, 20):
        raise ValueError("multiple levels: not supported")

    note = data.get("note")
    number = r"([+-]?\d+(?:\.\d+)?)"
    pairs = re.findall(r"\(\s*" + number + r"\s*,\s*" + number + r"\s*\)",
                       note if isinstance(note, str) else "")
    doors = [(Decimal(x), Decimal(y)) for x, y in pairs]
    if len(doors) != 3 or not set(doors) <= {(x, y) for x, y, z in xyz}:
        raise ValueError("expected three measured door positions in note")
    session = data.get("session")
    if not isinstance(session, Decimal) or not session.is_finite():
        raise ValueError("expected a numeric session")
    return session, xyz, doors


def distance_squared(a, b, x, y):
    """Squared distance between segment ab and the closed cell centred at (x,y)."""
    ax, ay = a[0] - x, a[1] - y
    bx, by = b[0] - x, b[1] - y
    dx, dy = bx - ax, by - ay
    q = QUARTER

    # Separating axes: both cell axes and the segment normal.
    if (min(ax, bx) <= q and max(ax, bx) >= -q and
            min(ay, by) <= q and max(ay, by) >= -q and
            abs(dx * ay - dy * ax) <= q * (abs(dx) + abs(dy))):
        return 0

    # Disjoint shapes: a closest pair includes an endpoint or a cell corner.
    def endpoint(u, v):
        return max(0, abs(u) - q) ** 2 + max(0, abs(v) - q) ** 2

    best = min(endpoint(ax, ay), endpoint(bx, by))
    length2 = dx * dx + dy * dy
    for cx in (-q, q):
        for cy in (-q, q):
            u, v = cx - ax, cy - ay
            # Strictly interior projections only. Also skips zero-length segments.
            if 0 < u * dx + v * dy < length2:
                best = min(best, (u * dy - v * dx) ** 2 / length2)
    return best


def raster(points, forward, right, tau):
    """Only join consecutive samples, even where another corridor is closer."""
    rows = [0] * len(forward)
    trail = set()
    # Geometric tolerance for the two axis checks in a diagonal stride
    # (at most 0.19 m per axis). This is not a measured corridor width.
    margin = QUARTER + tau

    def candidates(a, b, bounds):
        lo = max(bounds.start, ceil(2 * (min(a, b) - margin)))
        hi = min(bounds.stop - 1, floor(2 * (max(a, b) + margin)))
        return range(lo, hi + 1)

    for a, b in zip(points, points[1:] or points):
        for f in candidates(a[1], b[1], forward):
            for r in candidates(a[0], b[0], right):
                d2 = distance_squared(a, b, Fraction(r, 2), Fraction(f, 2))
                if d2 <= tau * tau:
                    rows[f - forward.start] |= 1 << (r - right.start)
                if d2 == 0:
                    trail.add((f, r))
    return rows, len(trail)


def c_number(value):
    literal = format(value, "f")
    return literal if "." in literal else literal + ".0"


def c_array(name, points):
    lines = ["    {" + ", ".join(map(c_number, p)) + "}," for p in points]
    return "\n".join([f"static const double {name}[][{len(points[0])}] = {{", *lines, "};"])


def picture(rows, forward, right, ox, oy):
    lines = ["# walkable   . blocked   +Y up, +X right (0.5 m per cell)", ""]
    row_labels = [f"{Decimal(f)/2:7.1f} {oy + Decimal(f)/2:9f}  " for f in forward]
    indent = max(map(len, row_labels))
    # Centre paired metre labels over tick marks every ten columns.
    ticks = right[::10]
    for title, offset in (("right", Decimal(0)), ("world X", ox)):
        labels = [str(offset + Decimal(r)/2) for r in ticks]
        line = title.ljust(indent - 5) + "".join(label.center(10) for label in labels)
        lines.append(line.rstrip())
    lines.append("forward   world Y".ljust(indent) +
                 "".join("|" if b % 10 == 0 else "-" for b in range(len(right))))
    for label, row in reversed(list(zip(row_labels, rows))):
        lines.append(label.rjust(indent) +
                     "".join("#" if row & (1 << b) else "." for b in range(len(right))))
    return "\n".join(lines)


def generate(args):
    raw = args.input.read_bytes()
    session, xyz, doors = read_measurement(raw)
    ox, oy, tau = args.origin_x, args.origin_y, args.tolerance_m
    if tau < 0:
        raise ValueError("tolerance must be non-negative")
    forward = range(args.forward_min, args.forward_max + 1)
    right = range(args.right_min, args.right_max + 1)
    if not forward or not right:
        raise ValueError("window minimum exceeds maximum")
    points = [(Fraction(x) - Fraction(ox), Fraction(y) - Fraction(oy)) for x, y, z in xyz]
    if not any(grid_index(x) in right and grid_index(y) in forward for x, y in points):
        raise ValueError("window contains no measured point")
    rows, trail = raster(points, forward, right, Fraction(tau))
    count = sum(bin(row).count("1") for row in rows)
    n, bits = len(rows), len(right)
    words = (bits + 31) // 32
    summary = (f"window {n} rows x {bits} bits, {count} walkable of {n * bits} cells "
               f"(tau={tau} m); trail-only (tau=0): {trail}")
    source = (f"Own measurement: OpenLeonida session {session}, {args.input.name}, "
              f"{len(xyz)} points.\n * SHA256: {hashlib.sha256(raw).hexdigest()}")
    packed = []
    for row in rows:
        packed.append("    " + " ".join(
            f"UINT32_C(0x{(row >> (32*w)) & 0xffffffff:08x})," for w in range(words)))
    word_lines = "\n".join(packed)
    inc = f"""/* {source}
 * Assumed frame: forward = Y - origin_y, right = X - origin_x; origin ({ox}, {oy}) m.
 * Half-metre centres: forward {Decimal(forward[0])/2}..{Decimal(forward[-1])/2} m,
 * right {Decimal(right[0])/2}..{Decimal(right[-1])/2} m. Rows increase forward.
 * Bits increase right, low u32 word first. Outside the window is blocked.
 * Walkable iff closed cell distance to the ordered polyline <= tau.
 * {summary}
 * No PandaMart data.
 */
static const uint32_t window_words[] = {{
{word_lines}
}};
static const deck_grid_t window_grid = {{window_words, {n}u, {bits}u, {words}u, {forward[0]}, {right[0]}}};
"""
    expect = f"""/* {source}
 * Raw world coordinates and totals for independent host checks.
 */
static const double origin_x = {c_number(ox)}, origin_y = {c_number(oy)};
static const double tolerance_m = {c_number(tau)};
enum {{ forward_min_h = {forward[0]}, forward_max_h = {forward[-1]},
       right_min_h = {right[0]}, right_max_h = {right[-1]},
       walkable_cells = {count}, trail_cells = {trail} }};
{c_array("world_xyz", xyz)}
{c_array("door_xy", doors)}
"""
    ascii_map = picture(rows, forward, right, ox, oy) + "\n\n" + summary + "\n"
    return summary, [(args.out_inc, inc), (args.out_expect, expect), (args.out_ascii, ascii_map)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=ROOT / "data/dek14-twee-zijgangen-195.json")
    parser.add_argument("--origin-x", type=decimal_arg, default="252.5")
    parser.add_argument("--origin-y", type=decimal_arg, default="-265.0")
    parser.add_argument("--forward-min", type=half_index, default="-12")
    parser.add_argument("--forward-max", type=half_index, default="12")
    parser.add_argument("--right-min", type=half_index, default="-10")
    parser.add_argument("--right-max", type=half_index, default="10")
    parser.add_argument("--tolerance-m", type=decimal_arg, default="0.20")
    parser.add_argument("--out-inc", type=Path, default=ROOT / "src/deck_floor_window.inc")
    parser.add_argument("--out-expect", type=Path, default=ROOT / "tests/dek14_walkmap_expect.inc")
    parser.add_argument("--out-ascii", type=Path, default=ROOT / "tools/dek14_walkmap_ascii.txt")
    parser.add_argument("--check", action="store_true", help="compare all outputs without writing")
    args = parser.parse_args()
    try:
        summary, outputs = generate(args)
        print(summary)
        changed = False
        for path, content in outputs:
            encoded = content.encode("utf-8")
            if args.check:
                if not path.is_file() or path.read_bytes() != encoded:
                    print(f"{path} missing or stale; regenerate without --check", file=sys.stderr)
                    changed = True
            else:
                path.write_bytes(encoded)
        return int(changed)
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    sys.exit(main())
