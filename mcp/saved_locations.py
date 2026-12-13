"""Saved teleport locations of the running OpenLeonida menu (Teleport > Saved locations), over the menu bridge.

The menu reads and writes /data/leonida/xml/teleports/*.xml itself (Leonida v0.6 format) through the resident
loader's file service; this module only relays the two menu tools. The name is typed on the Mac: OpenLeonida has
no PS5 keyboard, so this is the write side of XML Community for saved locations."""
import re, time
NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9 _-]{0,47}$')
DIR = '/data/leonida/xml/teleports/'

def _text(r):
    res = r.get('result') or {}
    txt = (res.get('content') or [{}])[0].get('text', '')
    if res.get('isError'):
        raise ValueError(txt or 'menu refused')
    return txt

def parse_list(txt):
    """'count=N last_save=..' followed by name|x|y|z lines -> dict."""
    head, _, body = txt.partition('\n')
    m = re.match(r'count=(\d+) last_save=(.*)$', head)
    if not m:
        raise ValueError('unexpected menu reply: ' + txt[:120])
    rows = []
    for line in body.splitlines():
        parts = line.rsplit('|', 3)
        if len(parts) != 4:
            raise ValueError('unexpected row: ' + line[:120])
        rows.append({'name': parts[0], 'x': float(parts[1]), 'y': float(parts[2]), 'z': float(parts[3])})
    if len(rows) != int(m.group(1)):
        raise ValueError('count %s but %d rows' % (m.group(1), len(rows)))
    return {'count': len(rows), 'last_save': m.group(2), 'locations': rows}

def list_locations(reload=False, tries=40):
    """The locations the menu currently shows. reload=True makes the menu re-read the folder first."""
    from teleport import _rpc
    for _ in range(4):
        txt = _text(_rpc('tools/call', {'name': 'saved_locations', 'arguments': {'reload': True} if reload else {}}, tries=tries))
        reload = False
        if txt != 'listing':
            return parse_list(txt)
        time.sleep(.5)
    raise ValueError('menu still listing the folder')

def save(name, x, y, z, tries=40):
    if not isinstance(name, str) or not NAME.match(name):
        raise ValueError('name: 1..48 letters, digits, spaces, - or _ (starts with a letter or digit)')
    for v in (x, y, z):
        if isinstance(v, bool) or not isinstance(v, (int, float)):
            raise ValueError('x,y,z must be numbers')
    from teleport import _rpc
    before = list_locations(tries=tries)['last_save']
    txt = _text(_rpc('tools/call', {'name': 'save_location', 'arguments': {'name': name, 'x': float(x), 'y': float(y), 'z': float(z)}}, tries=tries))
    listing = None
    for _ in range(12):                       # the write is served by the loader on a later menu tick
        listing = list_locations(tries=tries)
        if listing['last_save'] != before or any(r['name'] == name for r in listing['locations']):
            break
        time.sleep(.5)
    return {'reply': txt, 'path': DIR + name + '.xml', 'last_save': listing['last_save'], 'count': listing['count'],
            'present': any(r['name'] == name for r in listing['locations'])}
