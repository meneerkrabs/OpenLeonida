"""Decode the flat, unattached object subset used by the bridge fixture. No game I/O."""
import math
import xml.etree.ElementTree as ET

def decode(blob):
    if len(blob)>262144 or b'<!' in blob: raise ValueError('unsupported XML')
    root=ET.fromstring(blob)
    if root.tag!='SpoonerPlacements' or root.get('version')!='1': raise ValueError('not Spooner v1')
    rows=[]; seen=set()
    for p in root.findall('Placement'):
        def field(name):
            v=p.findtext(name)
            if v is None: raise ValueError('missing '+name)
            return v
        def number(name):
            v=float(field(name))
            if not math.isfinite(v): raise ValueError('nonfinite '+name)
            return v
        def flag(name):
            v=field(name).lower()
            if v not in ('true','false'): raise ValueError('bad '+name)
            return v=='true'
        a=p.find('Attachment'); h=int(field('InitialHandle')); model=int(field('ModelHash'),0)
        if a is None or a.get('isAttached')!='false' or field('Type')!='3':raise ValueError('only unattached objects supported')
        if h in seen or not 0<model<2**64:raise ValueError('invalid handle/model')
        seen.add(h);rows.append(dict(handle=h,model=hex(model),label=field('HashName'),transform={k:number('PositionRotation/'+k) for k in ('X','Y','Z','Pitch','Roll','Yaw')},scale=number('Scale'),frozen=flag('FrozenPos'),visible=flag('IsVisible')))
    if not rows:raise ValueError('empty map')
    return rows
