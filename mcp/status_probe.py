"""Challenge a separately running status-only build; never start or replace a loader."""
import secrets,time,re,json
from load_map import fs
DIR='/data/openleonida-status/'
def check():
    nonce=secrets.token_hex(16)
    files=fs('files_list',path=DIR)
    if files.get('path','').rstrip('/')!=DIR.rstrip('/'): raise ValueError('Status probe directory unavailable')
    fs('files_write',path=DIR+'request',text=nonce,create_only=False)
    for _ in range(16):
        time.sleep(.2)
        try: answer=json.loads(fs('files_read',path=DIR+'response',max_bytes=1024)['text'])
        except (ValueError,KeyError):continue
        if answer.get('nonce')!=nonce:continue
        if answer.get('protocol')!=1 or answer.get('build')!='status-12826d5508786560' or answer.get('component')!='openleonida-status-only' or not re.fullmatch('[a-f0-9]{32}',answer.get('session','')) or answer.get('menu_loaded') is not False:raise ValueError('Unexpected probe identity')
        return answer
    raise ValueError('No fresh reply from status-only build; loader and menu status unconfirmed')
