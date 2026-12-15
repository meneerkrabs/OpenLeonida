"""Ask the OpenLeonida menu itself, through the resident loader's file relay. No Remote Play, no controller."""
import json,re,secrets,time
from load_map import fs
DIR='/data/openleonida-menu-rpc/'
PAT=re.compile(r'menu_ready=true nonce=([0-9a-f]{32}) session=([0-9a-f]{32}) tick=(\d+)')
def parse(raw,nonce,rid):
    """Accept only this request's own answer; anything else means unknown."""
    try:r=json.loads(raw)
    except ValueError:return None
    if isinstance(r,dict) and r.get('id')==rid and isinstance(r.get('error'),dict):
        raise ValueError('menu: '+str(r['error'].get('message','error')))   # the loader relay answered for a silent menu: a named failure, not "unknown"
    if not isinstance(r,dict) or r.get('id')!=rid or 'result' not in r or r['result'].get('isError'):return None
    try:m=PAT.fullmatch(r['result']['content'][0]['text'])
    except (KeyError,IndexError,TypeError):return None
    if not m or m.group(1)!=nonce:return None
    return {'component':'openleonida-menu','menu_ready':True,'nonce':nonce,'session':m.group(2),'tick':int(m.group(3)),'request_id':rid}
def check(tries=40,delay=.25):
    n=secrets.token_hex(16);rid=secrets.randbelow(2**31)
    q=json.dumps({'jsonrpc':'2.0','id':rid,'method':'tools/call','params':{'name':'menu_status','arguments':{'nonce':n}}})
    fs('files_list',path=DIR)
    fs('files_write',path=DIR+'request',text=q,create_only=False)
    for _ in range(tries):
        time.sleep(delay)
        try:raw=fs('files_read',path=DIR+'response',max_bytes=4096)['text']
        except (ValueError,KeyError):continue
        a=parse(raw,n,rid)
        if a:return a
    raise ValueError('Geen vers menuantwoord: status onbekend')
