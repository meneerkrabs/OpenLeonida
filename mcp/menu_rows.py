"""Read and drive the rows of the running OpenLeonida menu over the menu bridge: no controller, no screen.

Relays the four menu tools of LeonidaMenu/src/mcp_menu.c (menu_page, menu_set, menu_run, menu_state) through
teleport._rpc and turns their text into dicts. A refusal by the menu (isError) and any reply that does not have the
expected shape raise ValueError."""
import re
from menu_rpc import MenuError

TYPES = {0: 'action', 1: 'submenu', 2: 'toggle', 3: 'slider', 4: 'choice', 5: 'text', 6: 'separator', 7: 'browse'}
INT32 = (-2 ** 31, 2 ** 31 - 1)
MAX_CALLS = 400            # a page is fetched in pieces of one reply each; this bounds the loop
_HEAD = re.compile(r'page=(-?\d+) title=(.*) count=(\d+)$', re.S)
_ROW = re.compile(r'(\d+)\|(\d+)\|(\d+)\|(-?\d+)\|(-|-?\d+)\|(.*)$', re.S)
_GONE = re.compile(r'(\d+)\|-\|-\|-\|-\|$')
_SET = re.compile(r'row=(-?\d+) value=(-?\d+)$')
_RAN = re.compile(r'ran action=(\d+) arg=(-?\d+)$')
_STATE = re.compile(r'open=([01]) page=(-?\d+) sel=(-?\d+) depth=(-?\d+)$')


def _int(name, v):
    if isinstance(v, bool) or not isinstance(v, int) or not INT32[0] <= v <= INT32[1]:
        raise ValueError(name + ' must be a 32-bit integer')
    return v


def _call(name, arguments, tries):
    from teleport import _rpc
    r = _rpc('tools/call', {'name': name, 'arguments': arguments}, tries=tries)
    if not isinstance(r, dict):
        raise ValueError('unexpected menu reply for ' + name)
    if 'error' in r:
        err = r['error']
        raise ValueError('%s: %s' % (name, err.get('message', err) if isinstance(err, dict) else err))
    res = r.get('result') or {}
    txt = (res.get('content') or [{}])[0].get('text', '')
    if res.get('isError'):
        raise MenuError('operation_failed', txt or name + ' refused')
    if not isinstance(txt, str):
        raise ValueError('unexpected menu reply for ' + name)
    return txt


def parse_page(txt):
    """One menu_page reply -> {'page','title','count','rows','truncated'}.

    A row is {'row','type','kind','action','arg','value','label'}; value is None when the row has none. A row the
    menu could not produce at that moment has type, kind, action, arg and value None and an empty label."""
    lines = txt.split('\n')
    m = _HEAD.match(lines[0])
    if not m:
        raise ValueError('unexpected menu_page reply: ' + txt[:120])
    truncated = len(lines) > 1 and lines[-1] == '...truncated'
    rows = []
    for line in lines[1:len(lines) - 1 if truncated else len(lines)]:
        gone, r = _GONE.match(line), _ROW.match(line)
        if gone:
            rows.append({'row': int(gone.group(1)), 'type': None, 'kind': None, 'action': None, 'arg': None,
                         'value': None, 'label': ''})
        elif r:
            t = int(r.group(2))
            rows.append({'row': int(r.group(1)), 'type': t, 'kind': TYPES.get(t, 'unknown'), 'action': int(r.group(3)),
                         'arg': int(r.group(4)), 'value': None if r.group(5) == '-' else int(r.group(5)),
                         'label': r.group(6)})
        else:
            raise ValueError('unexpected menu_page row: ' + line[:120])
    return {'page': int(m.group(1)), 'title': m.group(2), 'count': int(m.group(3)), 'rows': rows, 'truncated': truncated}


def menu_page(page, tries=None):
    """Every row of a menu page, fetched in as many replies as the 4096-byte reply cap needs.

    -> {'page','title','count','rows'}. Raises ValueError when the rows do not come back as 0..count-1 (a dynamic
    page whose length changed between two replies: call again)."""
    _int('page', page)
    first, rows, head = 0, [], None
    for _ in range(MAX_CALLS):
        part = parse_page(_call('menu_page', {'page': page, 'first': first} if first else {'page': page}, tries))
        if part['page'] != page:
            raise ValueError('menu_page answered for page %d, not %d' % (part['page'], page))
        if head is not None and (part['count'], part['title']) != (head['count'], head['title']):
            raise ValueError('menu page %d changed while it was being read' % page)
        head = part
        if [r['row'] for r in part['rows']] != list(range(first, first + len(part['rows']))):
            raise ValueError('menu_page rows out of order at row %d' % first)
        rows += part['rows']
        first += len(part['rows'])
        if not part['truncated']:
            if first != part['count']:
                raise ValueError('menu_page: count %d but %d rows' % (part['count'], first))
            return {'page': page, 'title': part['title'], 'count': part['count'], 'rows': rows}
        if not part['rows']:
            raise ValueError('menu_page: truncated reply without rows')
    raise ValueError('menu_page: page %d did not end after %d replies' % (page, MAX_CALLS))


def menu_set(page, row, value, tries=None):
    """Set a toggle, slider or choice row. The menu clamps; 'value' is what it stored, 'clamped' says it differs."""
    args = {'page': _int('page', page), 'row': _int('row', row), 'value': _int('value', value)}
    txt = _call('menu_set', args, tries)
    m = _SET.match(txt)
    if not m or int(m.group(1)) != row:
        raise ValueError('unexpected menu_set reply: ' + txt[:120])
    stored = int(m.group(2))
    return {'page': page, 'row': row, 'value': stored, 'requested': value, 'clamped': stored != value}


def menu_run(page, row, tries=None):
    """Press OK on an action, submenu or animation row. Sent once, never repeated."""
    args = {'page': _int('page', page), 'row': _int('row', row)}
    txt = _call('menu_run', args, tries)
    m = _RAN.fullmatch(txt)
    if m:
        return dict(args, kind='action', ran=True, action=int(m[1]), arg=int(m[2]))
    m = re.fullmatch(r'entered page=(\d+)', txt)
    if m:
        return dict(args, kind='submenu', entered_page=int(m[1]))
    m = re.fullmatch(r'anim accepted=(\d+)', txt)
    if m:
        if not int(m[1]):
            raise MenuError('operation_failed', 'animation request refused')
        return dict(args, kind='animation', accepted=int(m[1]))
    raise MenuError('invalid_reply', 'unexpected menu_run reply: ' + txt[:120])


def menu_state(tries=None):
    """-> {'open': bool, 'page', 'sel', 'depth'} of the running menu."""
    txt = _call('menu_state', {}, tries)
    m = _STATE.match(txt)
    if not m:
        raise ValueError('unexpected menu_state reply: ' + txt[:120])
    return {'open': m.group(1) == '1', 'page': int(m.group(2)), 'sel': int(m.group(3)), 'depth': int(m.group(4))}
