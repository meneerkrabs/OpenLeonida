#!/usr/bin/env python3
"""Onafhankelijke meetvalidator voor de PS5-vaarproef (alleen stdlib, offline, geen console).

Elke check heeft status "pass", "fail" of "onbekend". Ontbrekende of ongeldige velden geven
altijd "onbekend" (nooit stilzwijgend pass). Totaal: fail > onbekend > pass.

Genormaliseerde invoer (JSON):
{
 "source": "ps5_console",
 "expected_model": {"hash": "0x...", "extent": [bx, by, bz]},       # referentie (bijv. bootreferentie204)
 "model":  {"hash": "0x...", "name": "...", "extent": [..]},        # gemeten op het vaartuig
 "shore":  {"line": [[x, y], [x, y]]},                              # twee vaste walpunten
 "vessel": [{"t": s, "matrix": [[3],[3],[3],[3]]}, ...],            # 4x3: rij0 rechts, rij1 voor, rij2 omhoog, rij3 positie
 "player": [{"tag": "drop", "pos": [x,y,z], "basis": 4x3, "on_vehicle": 0|1, "local": [x,y,z]?}, ...],
 "save":   {"save_equals_post_restart": bool, "backup_matches": {..}, "original_changes": [..]}
}
Gebruik: voyage_validator.py meting.json            (genormaliseerd)
         voyage_validator.py --historisch flatpair205.json [--bootref bootreferentie204.json]
Exit 0 = alle checks pass, 1 = fail, 2 = onbekend.
"""
import json
import math
import os
import sys

CHECKS = ("modelidentiteit", "richting", "koerswijziging_wal", "speler_t.o.v._dek", "savecheck")


def _num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v)


def _vec(v, n):
    if isinstance(v, (list, tuple)) and len(v) == n and all(_num(c) for c in v):
        return [float(c) for c in v]
    return None


def _mat(m):
    if not isinstance(m, (list, tuple)) or len(m) != 4:
        return None
    rows = [_vec(r, 3) for r in m]
    return None if any(r is None for r in rows) else rows


def _r(status, reden, **metrics):
    return {"status": status, "reden": reden, "metrics": metrics}


def _unk(reden, **m):
    return _r("onbekend", reden, **m)


def _norm_angle(d):
    return (d + 180.0) % 360.0 - 180.0


def _heading(mat):
    f = mat[1]
    if math.hypot(f[0], f[1]) < 1e-6:
        return None
    return math.degrees(math.atan2(f[1], f[0]))


def _vessel_rows(data):
    out = []
    for i, s in enumerate(data.get("vessel") or []):
        if isinstance(s, dict) and _num(s.get("t")) and _mat(s.get("matrix")):
            out.append((float(s["t"]), _mat(s["matrix"])))
    out.sort(key=lambda x: x[0])
    return out


def check_model(data, ext_tol=0.05):
    exp, mod = data.get("expected_model"), data.get("model")
    if not isinstance(exp, dict) or not isinstance(exp.get("hash"), str):
        return _unk("referentiehash (expected_model.hash) ontbreekt")
    if not isinstance(mod, dict) or not isinstance(mod.get("hash"), str):
        return _unk("gemeten modelhash ontbreekt (slotnummer is geen identiteit)")
    h1, h2 = exp["hash"].lower(), mod["hash"].lower()
    if h1 != h2:
        return _r("fail", "modelhash wijkt af", verwacht=h1, gemeten=h2)
    ee, me = _vec(exp.get("extent"), 3), _vec(mod.get("extent"), 3)
    if ee and me and any(abs(a - b) > ext_tol for a, b in zip(ee, me)):
        return _r("fail", "extent wijkt af bij gelijke hash", verwacht=ee, gemeten=me)
    return _r("pass", "hash gelijk" + ("" if ee and me else "; extent niet vergeleken"), hash=h2)


def check_direction(data, min_move=0.5):
    rows = _vessel_rows(data)
    if len(rows) < 2:
        return _unk("minimaal 2 vessel-samples met t en 4x3 matrix nodig")
    (t0, a), (t1, b) = rows[0], rows[-1]
    if t1 - t0 <= 0:
        return _unk("tijdstempels niet oplopend")
    d = [b[3][0] - a[3][0], b[3][1] - a[3][1]]
    dist = math.hypot(*d)
    fwd = [(a[1][0] + b[1][0]) / 2, (a[1][1] + b[1][1]) / 2]
    n = math.hypot(*fwd)
    if n < 1e-6:
        return _unk("voor-as verticaal/ongeldig")
    along = (d[0] * fwd[0] + d[1] * fwd[1]) / n
    m = dict(afstand_m=round(dist, 3), langs_voor_as_m=round(along, 3),
             snelheid_ms=round(along / (t1 - t0), 3))
    if dist < min_move:
        return _unk("vaartuig bewoog < %.1f m; richting niet te bepalen" % min_move, **m)
    if abs(along) < 0.5 * dist:
        return _unk("beweging grotendeels dwars op voor-as (drift?)", **m)
    return _r("pass", "vooruit" if along > 0 else "achteruit", richting="vooruit" if along > 0 else "achteruit", **m)


def check_course(data, min_turn=5.0):
    line = (data.get("shore") or {}).get("line") if isinstance(data.get("shore"), dict) else None
    p, q = (_vec(line[0], 2), _vec(line[1], 2)) if isinstance(line, list) and len(line) == 2 else (None, None)
    if not p or not q or math.hypot(q[0] - p[0], q[1] - p[1]) < 1e-6:
        return _unk("walreferentie (shore.line, twee verschillende punten) ontbreekt")
    rows = _vessel_rows(data)
    if len(rows) < 2:
        return _unk("minimaal 2 vessel-samples nodig")
    wal = math.degrees(math.atan2(q[1] - p[1], q[0] - p[0]))
    h0, h1 = _heading(rows[0][1]), _heading(rows[-1][1])
    if h0 is None or h1 is None:
        return _unk("koers niet bepaalbaar")
    rel0, rel1 = _norm_angle(h0 - wal), _norm_angle(h1 - wal)
    dl = _norm_angle(rel1 - rel0)
    m = dict(wal_hoek_deg=round(wal, 2), rel_start_deg=round(rel0, 2), rel_eind_deg=round(rel1, 2),
             verandering_deg=round(dl, 2))
    if abs(dl) < min_turn:
        return _r("fail", "koerswijziging t.o.v. wal < %.1f graden" % min_turn, **m)
    return _r("pass", "koers veranderd t.o.v. wal", **m)


def _local(pos, basis):
    d = [pos[i] - basis[3][i] for i in range(3)]
    return [sum(d[i] * basis[k][i] for i in range(3)) for k in range(3)]


def check_player(data, min_deck_move=0.3, tol_local=0.1):
    pl = data.get("player")
    if not isinstance(pl, list) or len(pl) < 2:
        return _unk("minimaal 2 spelersamples nodig")
    pts, notes, flags = [], [], []
    for s in pl:
        if not isinstance(s, dict):
            return _unk("spelersample geen object")
        pos, basis = _vec(s.get("pos"), 3), _mat(s.get("basis"))
        if pos is None or basis is None:
            return _unk("spelersample mist pos of dek-basis (%s)" % s.get("tag"))
        loc = _local(pos, basis)
        rec = _vec(s.get("local"), 3)
        if rec and max(abs(a - b) for a, b in zip(loc, rec)) > tol_local:
            notes.append("%s: herberekend lokaal %s wijkt af van opgeslagen %s" % (
                s.get("tag"), [round(x, 2) for x in loc], rec))
        ov = s.get("on_vehicle")
        flags.append(ov if ov in (0, 1) else None)
        pts.append((pos, loc))
    if any(f is None for f in flags):
        return _unk("on_vehicle ontbreekt in minstens een sample")
    moves = [math.hypot(pts[i][1][0] - pts[i - 1][1][0], pts[i][1][1] - pts[i - 1][1][1]) for i in range(1, len(pts))]
    world = [math.hypot(pts[i][0][0] - pts[i - 1][0][0], pts[i][0][1] - pts[i - 1][0][1]) for i in range(1, len(pts))]
    m = dict(lokaal_dek_xy=[[round(c, 3) for c in p[1]] for p in pts], dek_verplaatsing_m=[round(x, 3) for x in moves],
             wereld_verplaatsing_m=[round(x, 3) for x in world], on_vehicle=flags, opmerkingen=notes)
    if not all(flags):
        return _r("fail", "speler niet overal op voertuig (on_vehicle=0)", **m)
    if max(moves) < min_deck_move:
        return _unk("speler stond stil t.o.v. dek (<%.1f m); beweging relatief aan dek niet aangetoond" % min_deck_move, **m)
    return _r("pass", "spelerbeweging t.o.v. dek gemeten, max %.2f m" % max(moves), **m)


def check_save(data):
    s = data.get("save")
    if not isinstance(s, dict):
        return _unk("geen savegegevens (alleen een kale save-vlag telt niet)")
    eq = s.get("save_equals_post_restart")
    bm = s.get("backup_matches")
    if eq is False or (isinstance(bm, dict) and bm and any(v is False for v in bm.values())):
        return _r("fail", "save wijkt af van backup/post-restart", save_equals_post_restart=eq, backup_matches=bm)
    ok_bm = isinstance(bm, dict) and bm and all(v is True for v in bm.values())
    if eq is True or ok_bm:
        return _r("pass", "save gelijk", save_equals_post_restart=eq, backup_matches=bm,
                  original_changes=s.get("original_changes"))
    return _unk("save_equals_post_restart/backup_matches ontbreken")


def validate(data):
    res = {"checks": {}, "source": None}
    if not isinstance(data, dict):
        res["checks"] = {c: _unk("invoer is geen object") for c in CHECKS}
    else:
        res["source"] = data.get("source")
        res["checks"] = {"modelidentiteit": check_model(data), "richting": check_direction(data),
                         "koerswijziging_wal": check_course(data), "speler_t.o.v._dek": check_player(data),
                         "savecheck": check_save(data)}
    st = [c["status"] for c in res["checks"].values()]
    res["status"] = "fail" if "fail" in st else ("onbekend" if "onbekend" in st else "pass")
    res["console_evidence"] = res["source"] == "ps5_console"
    return res


# ---- adapter voor historische meetfiles (docs/metingen) -------------------------------------
def from_flatpair(d, bootref=None, model_name="Flatdeck"):
    """flatpair205.json -> genormaliseerd. Neemt alleen over wat er echt staat."""
    out = {"source": "historisch:flatpair205", "vessel": [], "player": []}
    sm = d.get("samples") or []
    if sm and isinstance(sm[0], dict) and "m0" in sm[0] and "m" in sm[0] and _num(sm[0].get("dt")):
        out["vessel"] = [{"t": 0.0, "matrix": sm[0]["m0"]}, {"t": sm[0]["dt"], "matrix": sm[0]["m"]}]
    for s in sm:
        if isinstance(s, dict) and "tag" in s:
            out["player"].append({k: s.get(k) for k in ("tag", "pos", "basis", "on_vehicle", "local")})
    if bootref and model_name in (bootref.get("models") or {}):
        out["expected_model"] = {"hash": bootref["models"][model_name].get("hash"),
                                 "extent": bootref["models"][model_name].get("extent")}
    # geen gemeten hash/wal/save-detail in dit bestand -> bewust niet invullen
    return out


def main(argv):
    if len(argv) >= 3 and argv[1] == "--historisch":
        d = json.load(open(argv[2]))
        br = None
        if "--bootref" in argv:
            br = json.load(open(argv[argv.index("--bootref") + 1]))
        data = from_flatpair(d, br)
    elif len(argv) == 2:
        data = json.load(open(argv[1]))
    else:
        print(__doc__)
        return 2
    r = validate(data)
    print(json.dumps(r, indent=2, ensure_ascii=False))
    return {"pass": 0, "fail": 1}.get(r["status"], 2)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
