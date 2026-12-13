#!/usr/bin/env python3
"""Routecontrole cruiseschip: terminalbuis -> dek 14 -> lobby -> binnentrap -> stuurhut.

Offline en read-only: leest alleen JSON uit docs/metingen. Schrijft niets in de
metingen, praat met geen console en bouwt geen Flatdeck-bootroute.

Markeringen (elk met schakel, bewijsbestand en reden):
  ONTBREEKT      er is geen meting voor deze schakel
  TELESPRONG     twee opeenvolgende punten liggen verder uit elkaar dan lopen kan
                 (of een meting start via teleport/noclip op een andere plek)
  GEBLOKKEERD    de meting eindigt als 'geblokkeerd' / een deur is gesloten
  VAL            speler valt door de vloer (geen steun) in plaats van te lopen

Gebruik:  python3 route_check.py [--json] [--metingen PAD]
Exitcode: 0 = keten sluitend, 1 = minstens een markering (verwacht met huidige data).
"""
import argparse
import json
import math
import os
import sys

HIER = os.path.dirname(os.path.abspath(__file__))
STANDAARD_METINGEN = os.path.normpath(os.path.join(HIER, "..", "..", "..", "docs", "metingen"))

# Lopen: stappen in de metingen zijn 0.1-1.6 m. Alles boven deze grenzen is geen lopen.
MAX_STAP_XY = 2.5
MAX_STAP_Z = 1.0
DEUR_STRAAL = 1.0   # geblokkeerd eindpunt binnen deze afstand = gesloten deur bevestigd
GAT_STRAAL = 3.0    # lobbyloop binnen deze afstand van een doel = bereikt

# Vaste punten uit de metingen (wereldcoördinaten).
LOBBY_START = (253.0, -265.9, 37.79)
BINNENTRAP = (226.83, -258.95, 32.57)       # closest203.json: model 'trap', gevonden, fout 0.0
STUURHUT_HELM = (221.01, -255.52, 31.8)     # helm-proef203.json
GESLOTEN_DEUREN = {                         # dek14-twee-zijgangen-195.json (note)
    "boegdeur": (248.91, -272.37, 37.79),
    "middendeur": (250.14, -267.68, 37.79),
    "glasdeur_noord": (253.11, -257.31, 37.79),
}
TERMINAL_WOORDEN = ("terminal", "buis", "tube", "gangway", "boarding", "jetbridge")


# ---------------------------------------------------------------- basis
def afstand_xy(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def afstand_3d(a, b):
    return math.sqrt((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2)


def zoek_sprongen(punten, bron="", max_xy=MAX_STAP_XY, max_z=MAX_STAP_Z):
    """Geef elke stap die verder is dan lopen toelaat. punten = [[x,y,z],...]."""
    sprongen = []
    for i in range(1, len(punten)):
        a, b = punten[i - 1], punten[i]
        dxy = afstand_xy(a, b)
        dz = b[2] - a[2]
        if dxy > max_xy or abs(dz) > max_z:
            sprongen.append({"reeks": bron, "index": i, "van": list(a), "naar": list(b),
                             "dxy": round(dxy, 2), "dz": round(dz, 2)})
    return sprongen


def zoek_gaten_tussen_stukken(stukken, bron="", max_xy=MAX_STAP_XY, max_z=MAX_STAP_Z):
    """Einde van stuk i moet bij begin van stuk i+1 aansluiten."""
    sprongen = []
    for i in range(1, len(stukken)):
        if not stukken[i - 1] or not stukken[i]:
            continue
        a, b = stukken[i - 1][-1], stukken[i][0]
        dxy, dz = afstand_xy(a, b), b[2] - a[2]
        if dxy > max_xy or abs(dz) > max_z:
            sprongen.append({"reeks": "%s stuk %d->%d" % (bron, i - 1, i), "index": i,
                             "van": list(a), "naar": list(b),
                             "dxy": round(dxy, 2), "dz": round(dz, 2)})
    return sprongen


def mark(soort, schakel, bron, reden, **extra):
    m = {"soort": soort, "schakel": schakel, "bron": bron, "reden": reden}
    m.update(extra)
    return m


class Metingen(object):
    """Read-only lader met cache. Opent bestanden alleen om te lezen."""

    def __init__(self, pad=STANDAARD_METINGEN):
        self.pad = pad
        self._cache = {}

    def laad(self, naam):
        if naam not in self._cache:
            with open(os.path.join(self.pad, naam), "r", encoding="utf-8") as f:
                self._cache[naam] = json.load(f)
        return self._cache[naam]

    def bestaat(self, naam):
        return os.path.exists(os.path.join(self.pad, naam))

    def alle_json(self):
        for root, _d, files in os.walk(self.pad):
            for fn in sorted(files):
                if fn.endswith(".json"):
                    yield os.path.relpath(os.path.join(root, fn), self.pad)


def route_stukken(m, naam):
    """Route-JSON (legs) -> lijst van (status, punten)."""
    return [(l.get("status"), l["xyz"]) for l in m.laad(naam).get("legs", []) if l.get("xyz")]


# ---------------------------------------------------------------- schakels
def schakel_terminalbuis(m):
    """L0: terminalbuis -> dek 14. Zoek in ALLE metingen; alleen echte metingen tellen."""
    gevonden = []
    for naam in m.alle_json():
        try:
            tekst = json.dumps(m.laad(naam)).lower()
        except Exception:
            continue
        if any(w in tekst for w in TERMINAL_WOORDEN):
            gevonden.append(naam)
    # Python-bestanden/overige tekst: alleen informatief, geen meting.
    marks = []
    if not gevonden:
        marks.append(mark(
            "ONTBREEKT", "terminalbuis->dek14", "(geen bestand)",
            "Geen enkele meting bevat terminalbuis/gangway/boarding. De eerste gemeten positie "
            "op dek 14 is %s, bereikt via save/teleport. Er is geen loop vanuit de buis, geen "
            "buis-coördinaat en geen overgangsdeur." % (LOBBY_START,)))
    else:
        marks.append(mark("ONTBREEKT", "terminalbuis->dek14", ", ".join(gevonden),
                          "Trefwoord gevonden maar nog niet als pad geverifieerd; handmatig nakijken."))
    return {"schakel": "terminalbuis->dek14", "status": "ONTBREEKT", "bewijs": gevonden, "markeringen": marks}


def schakel_dek14_lobby(m):
    """L1: loop op dek 14 / lobby. Doorlopend bewijs + aaneensluiting."""
    marks, bewijs = [], []
    gang = m.laad("dek14-gang195.json")["continuous_walk_xyz"]
    bewijs.append("dek14-gang195.json")
    marks += [mark("TELESPRONG", "dek14->lobby", "dek14-gang195.json", "sprong in doorlopende loop", **s)
              for s in zoek_sprongen(gang, "dek14-gang195.json")]
    ref = route_stukken(m, "lobby-loopreferentie203.json")
    bewijs.append("lobby-loopreferentie203.json")
    for st, pts in ref:
        marks += [mark("TELESPRONG", "dek14->lobby", "lobby-loopreferentie203.json", "sprong", **s)
                  for s in zoek_sprongen(pts, "lobby-loopreferentie203.json")]
    herstart = route_stukken(m, "gangherstartroute.json")
    bewijs.append("gangherstartroute.json")
    pts_lijst = [p for _s, p in herstart]
    marks += [mark("TELESPRONG", "dek14->lobby", "gangherstartroute.json", "stukken sluiten niet aan", **s)
              for s in zoek_gaten_tussen_stukken(pts_lijst, "gangherstartroute.json")]
    for s, p in herstart:
        marks += [mark("TELESPRONG", "dek14->lobby", "gangherstartroute.json", "sprong", **sp)
                  for sp in zoek_sprongen(p, "gangherstartroute.json")]
    # Alle lobbymetingen op dek 14 moeten op z=37.79 blijven.
    zs = {round(p[2], 2) for p in gang + [q for _s, pts in ref + herstart for q in pts]}
    status = "OK" if not marks else "TELESPRONG"
    return {"schakel": "dek14->lobby", "status": status, "bewijs": bewijs, "z_waarden": sorted(zs),
            "gemeten_punten": len(gang) + sum(len(p) for _s, p in ref + herstart),
            "markeringen": marks}


def schakel_deuren(m):
    """L2: gesloten deuren in de lobby. Bevestig dat een geblokkeerd eindpunt bij elke deur ligt."""
    routes = ["boegdeur204route.json", "boegom204route.json", "deur204route.json",
              "deur3test205route.json", "deur4binnen205route.json", "deur4test205route.json",
              "deurR204route.json", "exit205route.json", "exitdoor205route.json",
              "glas205route.json", "omzuil205route.json", "uitdeur205route.json"]
    geblokkeerd = []
    for naam in routes:
        for st, pts in route_stukken(m, naam):
            if st == "geblokkeerd":
                geblokkeerd.append((naam, pts[-1]))
    marks, deuren = [], {}
    for dnaam, dpos in GESLOTEN_DEUREN.items():
        best = min(((afstand_xy(e, dpos), n, e) for n, e in geblokkeerd), key=lambda t: t[0])
        deuren[dnaam] = {"pos": list(dpos), "dichtste_blokkade_m": round(best[0], 2),
                         "bron": best[1], "eindpunt": list(best[2])}
        if best[0] <= DEUR_STRAAL:
            marks.append(mark("GEBLOKKEERD", "lobby-deur:" + dnaam, best[1],
                              "gesloten; geblokkeerd eindpunt %s op %.2f m van de deur. Geen meting "
                              "waarin de deur opengaat of doorgelopen wordt." % (list(best[2]), best[0]),
                              deur=list(dpos)))
        else:
            marks.append(mark("ONTBREEKT", "lobby-deur:" + dnaam, best[1],
                              "deur is gesloten volgens dek14-twee-zijgangen-195.json maar geen "
                              "geblokkeerd eindpunt binnen %.1f m (dichtste %.2f m)." % (DEUR_STRAAL, best[0])))
    return {"schakel": "lobby-deuren", "status": "GEBLOKKEERD", "deuren": deuren,
            "bewijs": routes, "markeringen": marks}


def schakel_lobby_trap(m):
    """L3: lobby -> binnentrap. Trap is gevonden, maar nergens lopend bereikt."""
    marks, bewijs = [], ["closest203.json"]
    cl = m.laad("closest203.json")
    trap = [r for r in cl["results"] if r.get("name") == "trap"][0]
    assert trap.get("found") and trap.get("match")
    trap_pos = tuple(trap["coords"])
    # 1. Afstand van verste lobbypunt (gemeten loop) tot de trap.
    lobby_pts = m.laad("dek14-gang195.json")["continuous_walk_xyz"]
    for _s, p in route_stukken(m, "gangherstartroute.json"):
        lobby_pts = lobby_pts + p
    d_min = min(afstand_xy(p, trap_pos) for p in lobby_pts)
    marks.append(mark("ONTBREEKT", "lobby->binnentrap", "dek14-gang195.json, gangherstartroute.json",
                      "Dichtste gelopen lobbypunt ligt %.1f m (xy) en %.1f m hoger dan de trap %s. "
                      "Geen loop van lobby naar trap; tussenliggende deur(en) zijn dicht." %
                      (d_min, min(lobby_pts, key=lambda p: afstand_xy(p, trap_pos))[2] - trap_pos[2], list(trap_pos)),
                      afstand_xy_m=round(d_min, 2)))
    # 2. Alle aanlooppogingen starten op teleport en lopen vast.
    pogingen = ["dek14-schacht197/aanloop203.json", "dek14-schacht197/klim203.json",
                "dek14-schacht197/tegenklim203.json", "dek14-schacht197/terug203.json"]
    for naam in pogingen:
        d = m.laad(naam)
        bewijs.append(naam)
        voor, begin = d["before"], d["track"][0]
        dxy, dz = afstand_xy(voor, begin), begin[2] - voor[2]
        marks.append(mark("TELESPRONG", "lobby->binnentrap", naam,
                          "meting start niet lopend: %s -> %s (%.1f m xy, dz %.2f)." %
                          (voor, begin, dxy, dz), van=list(voor), naar=list(begin),
                          dxy=round(dxy, 2), dz=round(dz, 2)))
        if d.get("result") == "geblokkeerd":
            end = d["track"][-1]
            marks.append(mark("GEBLOKKEERD", "lobby->binnentrap", naam,
                              "geblokkeerd op %s, %.2f m van de trap (noclip=%s, wall-pass=%s)." %
                              (end, afstand_xy(end, trap_pos), d.get("noclip"), d.get("walk_through_walls")),
                              eindpunt=end))
    # 3. noclip-meting door de schacht: val naar z -4 (geen vloer).
    meting = m.laad("dek14-schacht197/meting.json")
    bewijs.append("dek14-schacht197/meting.json")
    marks.append(mark("VAL", "lobby->binnentrap", "dek14-schacht197/meting.json",
                      "noclip-proef op %s liet de speler vallen tot z %.2f (geen steun); "
                      "terug naar lobby ging via teleport %s." %
                      (meting["noclip"][0], meting["released"][2], meting["return_by_teleport"])))
    return {"schakel": "lobby->binnentrap", "status": "ONTBREEKT", "trap": list(trap_pos),
            "bewijs": bewijs, "markeringen": marks}


def schakel_trap_stuurhut(m):
    """L4: binnentrap -> stuurhut. Alleen lift-marker (teleport) en een val door de blauwe vloer."""
    marks, bewijs = [], []
    lift = m.laad("dek14-schacht197/liftmarker197/lift-auto203.json")
    bewijs.append("dek14-schacht197/liftmarker197/lift-auto203.json")
    sprongen = zoek_sprongen(lift["path"], "lift-auto203.json")
    # path is bewust een teleport-reeks (34.81 -> 32.4 -> 31.8); markeer altijd.
    p0, p1 = lift["path"][0], lift["path"][-1]
    marks.append(mark("TELESPRONG", "binnentrap->stuurhut", "lift-auto203.json",
                      "lift/marker is een noclip-teleport van %s naar %s (dz %.2f), geen loop; marker=%s." %
                      (p0, p1, p1[2] - p0[2], lift.get("marker")), van=p0, naar=p1))
    retry = m.laad("dek14-schacht197/liftmarker197/lift-retry203.json")
    bewijs.append("dek14-schacht197/liftmarker197/lift-retry203.json")
    if not retry.get("marker"):
        marks.append(mark("ONTBREEKT", "binnentrap->stuurhut", "lift-retry203.json",
                          "herhaling gaf marker=False: lift-trigger niet reproduceerbaar."))
    helm = m.laad("dek14-schacht197/liftmarker197/helm-proef203.json")
    bewijs.append("dek14-schacht197/liftmarker197/helm-proef203.json")
    marks.append(mark("TELESPRONG", "binnentrap->stuurhut", "helm-proef203.json",
                      "helm bereikt via noclip=%s vanaf entry %s; spelerpositie %s. Geen loop." %
                      (helm["noclip"], helm["entry"], helm["before"])))
    # Originele blauwe vloer: val bij helm en daarom geen echte stuurhutvloer.
    for naam in ("blue214helm.json", "blue216ahead.json", "blue218ahead.json", "blue214center.json",
                 "blue217port.json"):
        d = m.laad(naam)
        bewijs.append(naam)
        z_eind = d["released"][-1][2]
        if z_eind < 20:
            marks.append(mark("VAL", "stuurhut-vloer", naam,
                              "los gelaten boven %s (hover z %.2f): valt naar z %.2f; geen vloer." %
                              (d["target"], d["path"][-1][2], z_eind), z_eind=z_eind))
    steun = []
    for naam in ("blue213T1.json", "blue216last.json", "blue216mid.json", "blue217other.json"):
        d = m.laad(naam)
        bewijs.append(naam)
        steun.append((naam, d["released"][-1]))
    marks.append(mark("ONTBREEKT", "stuurhut-vloer", ", ".join(n for n, _ in steun),
                      "alleen punten x 215.3-217.8 dragen (z 31.80-31.81); helm (221.01,-255.52) "
                      "en kamermidden vallen. Geen aaneengesloten loopbare vloer van trap naar helm."))
    # Eigen map-vloer is geen origineel bewijs.
    brug = m.laad("brug-L5-195.json")
    bewijs.append("brug-L5-195.json")
    marks.append(mark("ONTBREEKT", "stuurhut-vloer", "brug-L5-195.json",
                      "loop op %s is op door ons geplaatste map (%s), niet op de originele vloer; "
                      "geen bewijs voor de echte route." % (brug["walk_xyz"][0][0], brug["map"])))
    return {"schakel": "binnentrap->stuurhut", "status": "ONTBREEKT", "bewijs": bewijs, "markeringen": marks}


def controleer_keten(m=None):
    m = m or Metingen()
    schakels = [schakel_terminalbuis(m), schakel_dek14_lobby(m), schakel_deuren(m),
                schakel_lobby_trap(m), schakel_trap_stuurhut(m)]
    # Aansluiting tussen schakels: einde lobbyloop moet bij start volgende schakel liggen.
    overgangen = []
    lobby_eind = m.laad("dek14-gang195.json")["continuous_walk_xyz"][-1]
    for naam, doel in (("binnentrap", BINNENTRAP), ("stuurhut-helm", STUURHUT_HELM)):
        d = afstand_3d(lobby_eind, doel)
        overgangen.append({"naar": naam, "doel": list(doel), "afstand_3d_m": round(d, 1),
                           "sluit_aan": d <= GAT_STRAAL})
    alle = [x for s in schakels for x in s["markeringen"]]
    tellingen = {}
    for x in alle:
        tellingen[x["soort"]] = tellingen.get(x["soort"], 0) + 1
    return {"route": "terminalbuis -> dek14 -> lobby -> binnentrap -> stuurhut",
            "flatdeck_gebruikt": False,
            "schakels": schakels, "overgangen": overgangen,
            "tellingen": tellingen, "sluitend": len(alle) == 0}


def tekst_rapport(r):
    r_ = ["Route: " + r["route"], "Sluitend: %s" % ("ja" if r["sluitend"] else "NEE"),
          "Tellingen: " + ", ".join("%s=%d" % kv for kv in sorted(r["tellingen"].items())), ""]
    for s in r["schakels"]:
        r_.append("[%s] %s (%d markeringen)" % (s["status"], s["schakel"], len(s["markeringen"])))
        for x in s["markeringen"]:
            r_.append("   - %-11s %s | %s" % (x["soort"], x["bron"], x["reden"]))
    r_.append("")
    for o in r["overgangen"]:
        r_.append("overgang lobby-eind -> %s: %.1f m 3D, aansluitend: %s" %
                  (o["naar"], o["afstand_3d_m"], "ja" if o["sluit_aan"] else "nee"))
    return "\n".join(r_)


def main(argv=None):
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--metingen", default=STANDAARD_METINGEN)
    a = ap.parse_args(argv)
    r = controleer_keten(Metingen(a.metingen))
    print(json.dumps(r, indent=1, ensure_ascii=False) if a.json else tekst_rapport(r))
    return 0 if r["sluitend"] else 1


if __name__ == "__main__":
    sys.exit(main())
