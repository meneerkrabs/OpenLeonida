"""Teleport the player via the OpenLeonida menu's own action, over the loader file bridge. No Remote Play."""
import json,secrets,time
from load_map import fs
DIR='/data/openleonida-menu-rpc/'
def _rpc(method,params,tries=40,delay=.25):
    rid=secrets.randbelow(2**31)
    q=json.dumps({'jsonrpc':'2.0','id':rid,'method':method,'params':params})
    fs('files_list',path=DIR)
    fs('files_write',path=DIR+'request',text=q,create_only=False)
    for _ in range(tries):
        time.sleep(delay)
        try:raw=fs('files_read',path=DIR+'response',max_bytes=4096)['text']
        except (ValueError,KeyError):continue
        try:r=json.loads(raw)
        except ValueError:continue
        if isinstance(r,dict) and r.get('id')==rid:
            if isinstance(r.get('error'),dict):raise ValueError('menu: '+str(r['error'].get('message','error')))   # the relay answers a silent menu with an error: fail fast with its reason
            return r
    raise ValueError('Geen menuantwoord: onbekend of menu niet actief')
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
