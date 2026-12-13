"""Prepare rigid local anchors for Flatdeck, not an installed vehicle resource."""
from pathlib import Path
import json, math
HERE=Path(__file__).resolve().parent
DATA=HERE.parents[2]/'docs/metingen'
def load(name):return json.loads((DATA/(name+'.json')).read_text())
def build(name='Flatdeck'):
    donor=load('flatdeck238')['models'][name]
    ref=load('bootreferentie204')['models']['Flatdeck']
    if donor['hash']!=ref['hash'] or not all(donor.get(k)==1 for k in ('valid','vehicle','boat','seats')):
        raise ValueError('not the PS5-verified Flatdeck donor')
    entries=load('midden203')['models']
    points={n:p for n,h,p in entries if n.startswith('cruise_')}
    points['helm']=load('dek14-schacht197/liftmarker197/stuurproef236')['during']
    b,s=points['cruise_hull_bow'],points['cruise_hull_stern']
    origin=[(x+y)/2 for x,y in zip(b,s)]
    span=math.dist(b[:2],s[:2]);fx,fy=[(b[i]-s[i])/span for i in (0,1)]
    def local(p):
        x,y,z=[a-b for a,b in zip(p,origin)]
        return [fy*x-fx*y,fx*x+fy*y,z]
    return dict(status='anchors only; geometry, collision and waterline not installed',donor=donor,
        axis='right, forward, up; provisional pivot at midpoint of model origins',
        origin=origin,forward_xy=[fx,fy],local_m={n:local(p) for n,p in points.items()},
        donor_extent=ref['extent'],anchor_span_m=span,span_over_donor_length=span/ref['extent'][1],
        resources={n:h for n,h,p in entries if n in points},
        donor_entries={'base':[1366,27],'mid':[1366,19],'hi':[1366,29]})
if __name__=='__main__':
    d=build();(HERE/'flatdeck_anchors.json').write_text(json.dumps(d,indent=2,allow_nan=False))
    print(d['anchor_span_m'],d['span_over_donor_length'],d['local_m']['helm'])
