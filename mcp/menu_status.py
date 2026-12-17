"""Ask the OpenLeonida menu itself, through the resident loader's file relay. No Remote Play, no controller."""
import re,secrets
from load_map import fs
from menu_rpc import TIMEOUT, exchange, parse_reply
PAT=re.compile(r'menu_ready=true nonce=([0-9a-f]{32}) session=([0-9a-f]{32}) tick=(\d+)')
def parse(raw,nonce,rid):
    """Accept only this request's own answer; anything else means unknown."""
    r = parse_reply(raw, rid, 'menu_not_ready')
    if r is None:return None
    try:m=PAT.fullmatch(r['result']['content'][0]['text'])
    except (KeyError,IndexError,TypeError):return None
    if not m or m.group(1)!=nonce:return None
    return {'component':'openleonida-menu','menu_ready':True,'nonce':nonce,'session':m.group(2),'tick':int(m.group(3)),'request_id':rid}

def check(tries=None, delay=.25, *, timeout=TIMEOUT):
    nonce = secrets.token_hex(16)
    params = {'name': 'menu_status', 'arguments': {'nonce': nonce}}
    return exchange(fs, 'tools/call', params, lambda raw, rid: parse(raw, nonce, rid), tries, delay, timeout)
