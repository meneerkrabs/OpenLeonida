#!/usr/bin/env python3
"""Offline analyzer: loslaatpositie, eerste gemeten positie en horizontale verschuiving.

Alleen lezen van docs/metingen/blue*.json. Geen console, MCP of geheugen.
Definities (per run, alleen uit die run zelf):
  loslaat_positie      = laatste element van `path` (laatste commandopositie vlak voor loslaten)
  eerste_gemeten_pos   = eerste element van `released` (eerste meting na loslaten)
  horizontale_verschuiving_m = afstand in xy tussen die twee (dx, dy apart ook)
  verticale_verandering_m    = dz, apart gerapporteerd, niet in de horizontale afstand
`target` en `before` (startpunt) worden alleen als context overgenomen; er wordt GEEN
rand, vloergrens of steun/val-oordeel uit afgeleid. Waarden zijn op 0.01 m afgerond in de bron.
"""
import json, math, pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
LOGDIR = ROOT / 'docs' / 'metingen'
RES = 0.01  # afrondingsresolutie van de bronwaarden (m)

def _xyz(p):
    return isinstance(p, list) and len(p) == 3 and all(isinstance(v, (int, float)) for v in p)

def analyseer_log(d):
    """Geeft (resultaat, None) of (None, reden)."""
    path, rel = d.get('path'), d.get('released')
    if not isinstance(path, list) or not path or not all(map(_xyz, path)):
        return None, 'geen bruikbare `path`'
    if not isinstance(rel, list) or not rel or not all(map(_xyz, rel)):
        return None, 'geen bruikbare `released`'
    l, e = path[-1], rel[0]
    dx, dy, dz = e[0]-l[0], e[1]-l[1], e[2]-l[2]
    return {
        'loslaat_positie': l,
        'eerste_gemeten_positie': e,
        'horizontale_verschuiving_m': round(math.hypot(dx, dy), 4),
        'dx_m': round(dx, 4), 'dy_m': round(dy, 4),
        'verticale_verandering_m': round(dz, 4),
        'released_samples': len(rel),
        'released_stabiel': all(r == e for r in rel),
        'resolutie_m': RES,
        'verschuiving_boven_resolutie': math.hypot(dx, dy) > 1.5 * RES,
        'context': {'target': d.get('target'), 'before': d.get('before'),
                    'sessie': d.get('session')},
    }, None

def analyseer_map(logdir=LOGDIR):
    runs, overgeslagen = [], []
    for f in sorted(pathlib.Path(logdir).glob('blue*.json')):
        try:
            d = json.loads(f.read_text())
        except Exception as ex:
            overgeslagen.append({'bron': str(f), 'reden': f'ongeldige JSON: {ex}'}); continue
        r, why = analyseer_log(d) if isinstance(d, dict) else (None, 'geen object')
        if r is None:
            overgeslagen.append({'bron': str(f), 'reden': why})
        else:
            r['bron'] = str(f); r['run'] = f.stem; runs.append(r)
    return {
        'beschrijving': __doc__.strip().splitlines()[0],
        'definities': 'zie docstring in loslaat_analyse.py',
        'let_op': 'Geen rand afgeleid; startpunten/target zijn alleen context.',
        'runs': runs, 'overgeslagen': overgeslagen,
    }

if __name__ == '__main__':
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).with_name('loslaat_resultaat.json')
    res = analyseer_map()
    out.write_text(json.dumps(res, indent=2, ensure_ascii=False) + '\n')
    for r in res['runs']:
        print(f"{r['run']:18} los={r['loslaat_positie']} eerst={r['eerste_gemeten_positie']} "
              f"dxy={r['horizontale_verschuiving_m']:.2f} dz={r['verticale_verandering_m']:.2f}")
    print(f"{len(res['runs'])} geanalyseerd, {len(res['overgeslagen'])} overgeslagen -> {out}")
