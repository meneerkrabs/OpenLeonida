"""One file-relay request, one monotonic budget, and no retry of the write."""
import json
import secrets
import time

DIR = '/data/openleonida-menu-rpc/'
TIMEOUT = 25.0


class MenuError(ValueError):
    def __init__(self, code, message, layer='menu', **details):
        super().__init__(message)
        self.code, self.layer, self.details = code, layer, details

    def result(self, request_id):
        outcome = 'unknown'
        if self.code == 'invalid_args' and self.layer == 'mac':
            outcome = 'not_sent'
        elif self.code in ('menu_not_ready', 'mailbox_busy'):
            outcome = 'not_started'
        error = dict(code=self.code, message=str(self), layer=self.layer, request_id=request_id,
                     retryable=False, outcome=outcome, details=self.details)
        return {'isError': True, 'content': [{'type': 'text', 'text': f'{self.code}: {self}'}],
                'structuredContent': {'ok': False, 'error': error}}


def parse_reply(raw, rid, refusal='operation_failed'):
    try:
        reply = json.loads(raw)
    except (ValueError, TypeError):
        return None
    if not isinstance(reply, dict) or reply.get('id') != rid:
        return None
    err = reply.get('error')
    if isinstance(err, dict):
        code = err.get('code')
        if type(code) is not int:
            raise MenuError('invalid_reply', 'Missing relay error code', 'relay')
        reason = {-32001: 'timeout', -32002: 'mailbox_busy', -32003: 'game_disconnected',
                  -32603: 'invalid_reply', -32602: 'invalid_args'}.get(code, 'operation_failed')
        raise MenuError(reason, 'menu: ' + str(err.get('message', 'error')), 'relay', relay_code=code)
    result = reply.get('result')
    if not isinstance(result, dict):
        raise MenuError('invalid_reply', 'Missing menu result')
    content = result.get('content')
    first = content[0] if isinstance(content, list) and content else None
    text = first.get('text') if isinstance(first, dict) else None
    if result.get('isError'):
        raise MenuError(refusal, text or 'menu refused')
    if not isinstance(text, str) or not text:
        raise MenuError('invalid_reply', 'Missing menu result text')
    return reply


def exchange(fs, method, params, parse, tries, delay, timeout):
    # Older callers supply tries as a budget in polling intervals.
    status = method == 'tools/call' and params.get('name') == 'menu_status'
    # Legacy status callers also use delay=0 for a bounded number of immediate reads.
    polls = tries if status and delay == 0 and tries is not None and tries > 0 else None
    deadline = time.monotonic() + (timeout if tries is None or polls else tries * delay)
    rid = secrets.randbelow(2**31)
    request = json.dumps(dict(jsonrpc='2.0', id=rid, method=method, params=params), allow_nan=False)

    def remaining():
        left = deadline - time.monotonic()
        if left <= 0:
            raise MenuError('timeout', 'Menu response timeout', 'mac')
        return left

    def io(op, **kw):
        budget = min(8, remaining())
        try:
            value = fs(op, timeout=budget, **kw)
        except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
            remaining()
            # During startup the PS5 helper names the absent reply this way.
            missing_reply = f'HTTP 404: payload rejected FS_READ({DIR}response): fs_read_stat_failed'
            if op == 'files_read' and (isinstance(exc, FileNotFoundError) or
                    str(exc).endswith(missing_reply) or
                    any(t in str(exc).lower() for t in ('enoent', 'no such file', 'not found', 'does not exist'))):
                return None
            reason = getattr(exc, 'reason', exc)
            code = 'timeout' if isinstance(reason, TimeoutError) else 'transport_error'
            raise MenuError(code, str(exc), 'mac') from exc
        remaining()
        return value

    io('files_list', path=DIR)
    lost_ack = None
    try:
        io('files_write', path=DIR + 'request', text=request, create_only=False)
    except MenuError as exc:
        # Only a read-only status challenge can recover a lost acknowledgement.
        # Its existing parser still requires both this request ID and its nonce.
        if not status or not (isinstance(exc.__cause__, (TimeoutError, ConnectionError)) or
                              any(code in str(exc) for code in ('HTTP 502', 'HTTP 503', 'HTTP 504'))):
            raise
        lost_ack = exc
    while True:
        if polls is not None:
            if not polls:
                raise lost_ack or MenuError('timeout', 'Menu response timeout', 'mac')
            polls -= 1
        time.sleep(min(delay, remaining()))
        response = io('files_read', path=DIR + 'response', max_bytes=4096)
        if response is None:
            continue
        if not isinstance(response, dict) or not isinstance(response.get('text'), str):
            raise MenuError('invalid_reply', 'Missing response file text', 'relay')
        answer = parse(response['text'], rid)
        if answer is not None:
            return answer
