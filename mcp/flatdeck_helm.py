"""Flatdeck helm: status / activate / stop through the one menu toggle that is specific to Flatdeck.

The toggle is Vehicle extras (VEHX_HANDLING_PAGE) 124, row 1, type 2 (toggle), label exactly 'Flatdeck helm'.
Nothing here touches the generic boat path (ship_deck op 7), which works on any vehicle the player is in.
Before every set the live page is read and row, type and label must match exactly; after it the page is read again.
'active' only means the menu toggle holds the request; it is not proof that a Flatdeck moves."""
import menu_rows

PAGE, ROW, TYPE, LABEL = 124, 1, 2, 'Flatdeck helm'
CONTRACT = ('needs menu page %d row %d, type %d (toggle), label exactly %r, whose value is bound to a Flatdeck-only '
            'helm state (not ship_deck op 7, which accepts any vehicle)' % (PAGE, ROW, TYPE, LABEL))
NOTE = 'active is a request held by the menu toggle; movement of a Flatdeck is not proven by this tool'


def _read():
    """Live page 124 -> the verified row. ValueError (with the contract) on any mismatch; nothing is written."""
    page = menu_rows.menu_page(PAGE)
    rows = page['rows']
    if len(rows) <= ROW:
        raise ValueError('Flatdeck helm coupling missing: page %d has %d row(s); %s' % (PAGE, len(rows), CONTRACT))
    r = rows[ROW]
    if r['row'] != ROW or r['type'] != TYPE or r['label'] != LABEL:
        raise ValueError('Flatdeck helm coupling missing: page %d row %d is type=%r label=%r; %s'
                         % (PAGE, ROW, r['type'], r['label'], CONTRACT))
    if r['value'] not in (0, 1):
        raise ValueError('Flatdeck helm row has no 0/1 value (%r)' % (r['value'],))
    head = rows[0]
    prefix = 'Helm status: '
    status = (head['label'][len(prefix):] if head['row'] == 0 and head['type'] == 5
              and head['label'].startswith(prefix) else 'UNKNOWN')
    return dict(r, helm_status=status)


def _report(r, **extra):
    return {'tool': 'flatdeck_helm', 'page': PAGE, 'row': ROW, 'label': r['label'],
            'helm_status': r['helm_status'], 'active': r['value'] == 1, 'movement_proven': False, 'note': NOTE, **extra}


def status():
    return _report(_read())


def _set(value):
    _read()
    res = menu_rows.menu_set(PAGE, ROW, value)
    if res['value'] != value:
        raise ValueError('Flatdeck helm: menu stored %r instead of %d' % (res['value'], value))
    after = _read()
    if after['value'] != value:
        raise ValueError('Flatdeck helm: readback %r after setting %d (%s)' % (after['value'], value, after['helm_status']))
    return _report(after, changed=True)


def activate():
    return _set(1)


def stop():
    return _set(0)


ACTIONS = {'status': status, 'activate': activate, 'stop': stop}


def run(action):
    if action not in ACTIONS:
        raise ValueError('action must be one of: status, activate, stop')
    return ACTIONS[action]()
