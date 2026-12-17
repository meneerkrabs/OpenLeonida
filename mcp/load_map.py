"""Activate an existing map on the paired PS5. Requires Saved maps (XML) open."""
import base64,json,pathlib,re,subprocess,time,urllib.request,xml.etree.ElementTree as ET
HOST='192.168.178.73';URL='http://127.0.0.1:19113/mcp';MAPS='/data/leonida/xml/spooner/maps/';LOG='/data/leonida/logs/menu.log'
def api(tool,*,timeout=8,**kw):
    body=json.dumps({'jsonrpc':'2.0','id':1,'method':'tools/call','params':{'name':tool,'arguments':kw}}).encode();req=urllib.request.Request(URL,data=body,headers={'Content-Type':'application/json','Accept':'application/json, text/event-stream'});
    with urllib.request.urlopen(req,timeout=timeout) as f:r=json.load(f)['result']
    if r.get('isError'):raise ValueError(r['content'][0]['text'][:250])
    return r
def fs(t,**kw):return api(t,console=HOST,**kw)['structuredContent']
def load(name):
    if not isinstance(name,str) or not re.fullmatch(r'[\w -]{1,60}',name):raise ValueError('Expected exact map display name (no path)')
    match=[];ls=fs('files_list',path=MAPS)
    if ls['truncated']:raise ValueError('Incomplete map listing')
    for e in ls['entries']:
        if e['kind']!='file' or not e['name'].endswith('.xml') or '/' in e['name']:continue
        if e['size']>262144:raise ValueError('Map too large to validate')
        root=ET.fromstring(fs('files_read',path=MAPS+e['name'],max_bytes=262144)['text']);
        if root.get('name')==name:match.append(len(root.findall('Placement')))
    if len(match)!=1 or not 1<=match[0]<=32:raise ValueError('Expected exactly one installed map with 1–32 placements')
    session=api('rp_session')['structuredContent'];sid=session.get('session');ctx=dict(console=HOST,session=sid)
    if not sid or session.get('host')!=HOST:raise ValueError('No paired Remote Play session')
    def snap(**kw):
        r=api('rp_frame',**ctx,max_width=1280,**kw);meta=next(json.loads(c['text']) for c in r['content'] if c['type']=='text' and c['text'].startswith('{'));return r,meta
    def view():
        _,m=snap();api('rp_settings',**ctx,keyframe=True);time.sleep(.35);r,n=snap(after=m['frame_id']);
        if n['frame_id']==m['frame_id'] or n['frame_age_ms']>1800:raise ValueError('No fresh menu frame')
        pic=base64.b64decode(next(c['data'] for c in r['content'] if c['type']=='image'));return json.loads(subprocess.run([str(pathlib.Path(__file__).with_name('menu_ocr'))],input=pic,capture_output=True,timeout=6,check=True).stdout)
    def press(b):api('rp_input',**ctx,buttons=[b],duration_ms=100);time.sleep(.4)
    for i in range(len(ls['entries'])+5):
        v=view();alltext=' '.join(v['all']);
        if 'Spooner maps' not in alltext or 'Save all spawned as a map' not in alltext:raise ValueError('Open Object Spooner > Saved maps (XML); nothing activated')
        if 'Spawn' not in alltext or 'Cross on a map' not in alltext:raise ValueError('Select Spawn mode first; nothing activated')
        if v['selected']==name:break
        press('down')
    else:raise ValueError('Exact highlighted map not recognized; nothing activated')
    offset=fs('files_stat',path=LOG)['size'];press('cross');deadline=time.monotonic()+9
    while time.monotonic()<deadline:
        time.sleep(.4);size=fs('files_stat',path=LOG)['size'];
        if size<=offset:continue
        log=fs('files_read',path=LOG,offset=offset,max_bytes=min(65536,size-offset))['text'];act=re.search(r"P act p\d+ '"+re.escape(name)+r"'",log)
        if not act:continue
        tail=log[act.end():];tail=re.split(r' P act p\d+',tail,1)[0];m=re.search(r'kind 4 loaded: (\d+) there, (\d+) not \(\+(\d+) left out',tail)
        if m:
            got,missing,skipped=map(int,m.groups());
            if (got,missing,skipped)!=(match[0],0,0):raise ValueError('Partial load: '+m.group()+'; do not retry automatically')
            return dict(name=name,loaded=got,missing=missing,skipped=skipped,source='new Leonida menu.log records')
    raise ValueError('Activation sent once but not confirmed. Do not retry automatically.')
