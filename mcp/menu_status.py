"""Ask the OpenLeonida menu itself, through the resident loader's file relay. No Remote Play, no controller."""
import json,re,secrets,time
from load_map import fs
DIR='/data/openleonida-menu-rpc/'
PAT=re.compile(r'menu_ready=true nonce=([0-9a-f]{32}) session=([0-9a-f]{32}) tick=(\d+)')
def parse(raw,nonce,rid):
    """Accept only this request's own answer; anything else means unknown."""
    try:r=json.loads(raw)
    except ValueError:return None
    if not isinstance(r,dict) or r.get('id')!=rid or 'result' not in r or r['result'].get('isError'):return None
    try:m=PAT.fullmatch(r['result']['content'][0]['text'])
    except (KeyError,IndexError,TypeError):return None
    if not m or m.group(1)!=nonce:return None
    return {'component':'openleonida-menu','menu_ready':True,'nonce':nonce,'session':m.group(2),'tick':int(m.group(3)),'request_id':rid}
def transient(exc):
    if getattr(exc, 'code', None) is not None:
        return exc.code in (502,503,504)
    return isinstance(exc, (TimeoutError,ConnectionError)) or bool(re.search(
        r'HTTP 50[234]\b|ava1_unreachable|timed out|connection (lost|closed|reset)', str(exc), re.I))

def check(tries=40,delay=.25):
    n=secrets.token_hex(16);rid=secrets.randbelow(2**31)
    q=json.dumps({'jsonrpc':'2.0','id':rid,'method':'tools/call','params':{'name':'menu_status','arguments':{'nonce':n}}})
    fs('files_list',path=DIR)
    # An interrupted acknowledgement does not tell us whether the request landed.
    # Only read the same challenge's result. Never resend the write.
    ack_error = read_error = None
    limit = time.monotonic() + 16
    try:
        fs('files_write',path=DIR+'request',text=q,create_only=False)
    except (ValueError, OSError) as exc:
        if not transient(exc):
            raise
        ack_error = exc
    for _ in range(tries):
        if time.monotonic() >= limit:
            break
        time.sleep(delay)
        try:
            raw=fs('files_read',path=DIR+'response',max_bytes=4096)['text']
        except (ValueError, OSError, KeyError) as exc:
            read_error = exc
            continue
        read_error = None
        a=parse(raw,n,rid)
        if a:
            return a
    if ack_error is not None:
        raise ValueError(f'Statusbevestiging ontbreekt; niet herhaald: {ack_error}') from ack_error
    if read_error is not None:
        raise ValueError(f'Statusantwoord niet leesbaar: {read_error}') from read_error
    raise ValueError('Geen vers menuantwoord: status onbekend')
