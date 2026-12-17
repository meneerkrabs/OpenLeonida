"""Teleport the player via the OpenLeonida menu's own action, over the loader file bridge. No Remote Play."""
from load_map import fs
from menu_rpc import TIMEOUT, exchange, parse_reply


def _rpc(method, params, tries=None, delay=.25, *, timeout=TIMEOUT):
    return exchange(fs, method, params, parse_reply, tries, delay, timeout)


def teleport(x,y,z):
    for v in (x,y,z):
        if isinstance(v,bool) or not isinstance(v,(int,float)):raise ValueError('x,y,z moeten getallen zijn')
    # Same policy as tp_floor_target in tp_safety.h, including the Z+1 probe.
    if not (-50000 <= x <= 50000 and -50000 <= y <= 50000 and -50000 <= z <= 49999):
        raise ValueError('x,y,z moeten eindig zijn en binnen ±50000 m vallen (z maximaal 49999)')
    r=_rpc('tools/call',{'name':'teleport','arguments':{'x':float(x),'y':float(y),'z':float(z)}})
    res=r.get('result') or {}
    txt=(res.get('content') or [{}])[0].get('text','')
    if res.get('isError'):raise ValueError(txt or 'teleport geweigerd')
    return {'queued':True,'reply':txt,'x':x,'y':y,'z':z}
