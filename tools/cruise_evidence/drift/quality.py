"""Offline meetkwaliteitscontrole voor drift-proeven. Geen live toegang.

Genormaliseerd formaat (proef = dict):
  {"observations": [{"tag": "drift|idle|walk", "motion": "turn|straight",
     "tick_before": int, "tick_after": int, "vehicle_id": str,
     "pos": [x,y,z], "pivot": [x,y,z], "yaw_rate": float(rad/s),
     "seam": bool, "seam_jump": float(m, verplicht)}],
   "thresholds": {"turn_rate": f, "min_pivot_xy": f, "seam_jump": f}}
Pivotvoorwaarde: horizontale (x,y) afstand tot pivot >= min_pivot_xy (buiten de pivot).
Idle en walk: elk minstens 2x per bewegingstype (turn en straight), elk eigen tick.
Een proef slaagt alleen als ALLE checks slagen; ontbrekende data = falen.
"""
import json, math, sys

# Drempels zijn NIET gemeten en dus niet verzonnen: ze komen uit t["thresholds"]
# (turn_rate rad/s, min_pivot_xy m, seam_jump m). Ontbreken = falen.
TURN_RATE = MIN_PIVOT_XY_M = SEAM_JUMP_M = None
THRESHOLD_KEYS = ("turn_rate", "min_pivot_xy", "seam_jump")
REQUIRED_TAGS = ("drift", "idle", "walk")


def _d(a, b):
    return math.dist(a, b)


def _ok(v):
    return isinstance(v, (list, tuple)) and len(v) == 3 and all(isinstance(x, (int, float)) for x in v)


def _num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v)


def _thr(t):
    th = t.get("thresholds")
    th = th if isinstance(th, dict) else {}
    return {k: th[k] for k in THRESHOLD_KEYS if _num(th.get(k)) and th[k] > 0}


def check_trial(t):
    """Geeft {check_naam: (bool, reden)}."""
    obs = t.get("observations") or []
    th = _thr(t)
    miss_th = [k for k in THRESHOLD_KEYS if k not in th]
    r = {"thresholds": (not miss_th, f"ontbrekende/ongeldige drempels: {miss_th}" if miss_th else "ok")}
    bad = [i for i, o in enumerate(obs)
           if not isinstance(o.get("tick_before"), int) or o.get("tick_before") != o.get("tick_after")]
    r["same_tick"] = (bool(obs) and not bad, f"observaties zonder gelijke tick: {bad}" if bad or not obs else "ok")
    ids = {o.get("vehicle_id") for o in obs}
    missing = None in ids or "" in ids
    r["vehicle_identity"] = (bool(obs) and not missing and len(ids) == 1,
                             f"ids={sorted(map(str, ids))}" + (" (ontbrekend)" if missing else ""))
    # idle/walk: per bewegingstype (turn, straight) elk >=2 observaties op verschillende ticks,
    # en geen tick gedeeld tussen idle en walk
    problems = []
    ticks = {}
    for o in obs:
        ticks.setdefault(o.get("tag"), set()).add(o.get("tick_before"))
    shared = (ticks.get("idle", set()) & ticks.get("walk", set())) - {None}
    if shared:
        problems.append(f"gedeelde tick idle/walk {sorted(shared)}")
    for m in ("turn", "straight"):
        for tag in ("idle", "walk"):
            tk = [o.get("tick_before") for o in obs if o.get("tag") == tag and o.get("motion") == m]
            if len({x for x in tk if x is not None}) < 2:
                problems.append(f"{tag}/{m}: {len(tk)} obs, <2 unieke ticks")
    r["idle_walk_separate"] = (not problems, "; ".join(problems) or "ok")
    dr = [o for o in obs if o.get("tag") == "drift"]
    kinds = {o.get("motion") for o in dr}
    tr = th.get("turn_rate")
    nov = [i for i, o in enumerate(obs) if o.get("tag") == "drift" and not _num(o.get("yaw_rate"))]
    incons = [] if tr is None else [i for i, o in enumerate(obs) if o.get("tag") == "drift" and _num(o.get("yaw_rate"))
              and (abs(o["yaw_rate"]) > tr) != (o.get("motion") == "turn")]
    r["turn_vs_straight"] = (tr is not None and {"turn", "straight"} <= kinds and not incons and not nov,
                             f"motion={sorted(map(str, kinds))}; inconsistent={incons}; zonder yaw_rate={nov}")
    mn = th.get("min_pivot_xy")
    pb = []
    for i, o in enumerate(obs):
        p, v = o.get("pos"), o.get("pivot")
        if mn is None or not (_ok(p) and _ok(v)) or math.dist(p[:2], v[:2]) < mn:
            pb.append(i)
    r["pivot_distance"] = (bool(obs) and not pb,
                           f"pos/pivot ontbreekt of horizontaal < min_pivot_xy: {pb}" if pb or not obs else "ok")
    sj = th.get("seam_jump")
    sb = [i for i, o in enumerate(obs) if not isinstance(o.get("seam"), bool) or not _num(o.get("seam_jump"))
          or sj is None or (o["seam_jump"] > sj and not o["seam"])]
    r["seam_marked"] = (bool(obs) and not sb, f"seam/seam_jump ontbreekt of ongemarkeerde sprong: {sb}" if sb or not obs else "ok")
    return r


def passes(t):
    return all(ok for ok, _ in check_trial(t).values())


def from_flatpair(d):
    """Adapter voor legacy flatpair-metingen; vult alleen wat echt bestaat in."""
    obs = []
    for s in d.get("samples", []):
        if "tag" not in s:
            continue
        b, a = s.get("before"), s.get("after")
        basis = s.get("basis")
        pivot = basis[3] if basis and len(basis) > 3 else None
        tag = s["tag"]
        obs.append({
            "tag": "drift" if tag == "drop" else tag,
            "motion": None,                       # niet gemeten
            "tick_before": None,                  # alleen tijdstempels t1/t2 (floats), geen ticks
            "tick_after": None,
            "vehicle_id": None,                   # alleen 'slot'/matrix, geen identiteit
            "pos": s.get("pos"), "pivot": pivot,
            "yaw_rate": None,
            "seam": None,                         # niet gemarkeerd
            "seam_jump": None,                    # geen expliciete naadmeting
        })
    return {"observations": obs}


def main(path):
    d = json.load(open(path))
    t = from_flatpair(d) if "samples" in d else d
    res = check_trial(t)
    for k, (ok, why) in res.items():
        print(f"{'PASS' if ok else 'FAIL'} {k}: {why}")
    print("VERDICT:", "GESLAAGD" if passes(t) else "NIET GESLAAGD")
    return 0 if passes(t) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
