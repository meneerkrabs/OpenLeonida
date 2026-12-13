#!/usr/bin/env python3
"""Offline validator voor PS5-rompmetingen (alleen stdlib, geen netwerk/console).

Invoer (JSON):
{
  "source": "ps5_console",            # herkomst; alleen dit telt als consolebewijs
  "quay": {"A": [x, y], "B": [x, y]}, # twee vaste kadepunten
  "samples": [ {"t": s, "bow": [x, y], "stern": [x, y]}, ... ]
}
Posities zijn coordinaten in hetzelfde kadeframe (meter). Per sample wordt boeg/achtersteven
t.o.v. A en B uitgedrukt (afstanden), de rigide boeg-achtersteven afstand getoetst, de koers
(atan2 van achtersteven->boeg, radialen) berekend en vooruit/achteruit bepaald uit de
beweging van het rompmidden langs die koers.

Gebruik: hull_validator.py meting.json  (exit 0 = geldig, 1 = afgewezen)
"""
import json
import math
import sys

CONSOLE_SOURCE = "ps5_console"


def _pt(v):
    if (not isinstance(v, (list, tuple)) or len(v) != 2 or
            any(isinstance(c, bool) or not isinstance(c, (int, float)) or not math.isfinite(c) for c in v)):
        return None
    return (float(v[0]), float(v[1]))


def _d(p, q):
    return math.hypot(p[0] - q[0], p[1] - q[1])


def validate(data, rigid_tol=0.05, quay_tol=1e-6, min_move=0.05, min_len=1.0, min_samples=2):
    """Geeft dict met valid, errors, en metrics terug. Verzint nooit waarden."""
    errors = []
    res = {"valid": False, "console_evidence": False, "errors": errors}
    if not isinstance(data, dict):
        errors.append("invoer is geen object")
        return res
    src = data.get("source")
    res["source"] = src
    quay = data.get("quay")
    if not isinstance(quay, dict) or _pt(quay.get("A")) is None or _pt(quay.get("B")) is None:
        errors.append("kadepunten A en B ontbreken of ongeldig")
        qa = qb = None
    else:
        qa, qb = _pt(quay["A"]), _pt(quay["B"])
        if _d(qa, qb) < 1e-9:
            errors.append("kadepunten A en B vallen samen")
    samples = data.get("samples")
    if not isinstance(samples, list) or len(samples) < min_samples:
        errors.append("minimaal %d samples nodig" % min_samples)
        return res
    rows, last_t = [], None
    for i, s in enumerate(samples):
        if not isinstance(s, dict):
            errors.append("sample %d geen object" % i); continue
        t = s.get("t")
        bow, stern = _pt(s.get("bow")), _pt(s.get("stern"))
        if isinstance(t, bool) or not isinstance(t, (int, float)) or not math.isfinite(t):
            errors.append("sample %d: t ontbreekt/ongeldig" % i); continue
        if bow is None or stern is None:
            errors.append("sample %d: boeg of achtersteven ontbreekt/ongeldig" % i); continue
        if last_t is not None and t <= last_t:
            errors.append("sample %d: tijd niet strikt stijgend" % i); continue
        # eigen kadepunten per sample moeten vast zijn
        sq = s.get("quay")
        if sq is not None:
            if not isinstance(sq, dict) or _pt(sq.get("A")) is None or _pt(sq.get("B")) is None:
                errors.append("sample %d: quay ongeldig" % i); continue
            if qa and (_d(_pt(sq["A"]), qa) > quay_tol or _d(_pt(sq["B"]), qb) > quay_tol):
                errors.append("sample %d: kadepunt is verschoven (niet vast)" % i); continue
        last_t = t
        L = _d(bow, stern)
        if L < min_len:
            errors.append("sample %d: rompafstand %.3f < %.2f" % (i, L, min_len)); continue
        rows.append({"t": t, "bow": bow, "stern": stern, "length": L,
                     "heading_rad": math.atan2(bow[1] - stern[1], bow[0] - stern[0]),
                     "bow_to_A": _d(bow, qa) if qa else None, "bow_to_B": _d(bow, qb) if qb else None,
                     "stern_to_A": _d(stern, qa) if qa else None, "stern_to_B": _d(stern, qb) if qb else None})
    if len(rows) != len(samples):
        return res  # elk ongeldig sample wijst het geheel af
    lens = [r["length"] for r in rows]
    spread = max(lens) - min(lens)
    res["length_mean"] = sum(lens) / len(lens)
    res["length_spread"] = spread
    if spread > rigid_tol:
        errors.append("niet rigide: afstandsspreiding %.4f > %.4f" % (spread, rigid_tol))
    h0 = rows[0]["heading_rad"]
    res["heading_rad"] = h0
    res["heading_samples_rad"] = [r["heading_rad"] for r in rows]
    # koers t.o.v. kade en vooruit/achteruit via verplaatsing van rompmidden
    mid = [((r["bow"][0] + r["stern"][0]) / 2, (r["bow"][1] + r["stern"][1]) / 2) for r in rows]
    dx, dy = mid[-1][0] - mid[0][0], mid[-1][1] - mid[0][1]
    hm = math.atan2(math.sin(rows[0]["heading_rad"]) + math.sin(rows[-1]["heading_rad"]),
                    math.cos(rows[0]["heading_rad"]) + math.cos(rows[-1]["heading_rad"]))
    along = dx * math.cos(hm) + dy * math.sin(hm)
    res["displacement"] = [dx, dy]
    res["along_heading_m"] = along
    if abs(along) < min_move:
        errors.append("geen aantoonbare beweging (%.4f m langs koers)" % along)
        res["direction"] = None
    else:
        res["direction"] = "vooruit" if along > 0 else "achteruit"
    res["rows"] = rows
    if src != CONSOLE_SOURCE:
        # structureel geldig, maar niet als consolebewijs te gebruiken
        res["note"] = "source=%r is geen consolebewijs (verwacht %r)" % (src, CONSOLE_SOURCE)
    res["valid"] = not errors
    res["console_evidence"] = res["valid"] and src == CONSOLE_SOURCE
    return res


def main(argv):
    if len(argv) != 2:
        print(__doc__); return 2
    try:
        with open(argv[1]) as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        print(json.dumps({"valid": False, "console_evidence": False, "errors": ["kan invoer niet lezen: %s" % e]}))
        return 1
    r = validate(data)
    r.pop("rows", None)
    print(json.dumps(r, indent=2))
    return 0 if r["valid"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
