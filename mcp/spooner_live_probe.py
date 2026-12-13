#!/usr/bin/env python3
"""One v0.6 object enqueue, offline by default. See INTEGRATION.md before opting in."""
import argparse
import json
import math
import re
import struct
import sys
import time
from typing import Optional, TypeVar

_T = TypeVar('_T')


def required(value: Optional[_T]) -> _T:
    if value is None:
        raise ValueError('missing live tool reply')
    return value


PLAYER, COORDS = 0x707C1D0, 0x6F5D2E0  # native_handlers.tsv and fx.c
VALID, REQUEST, LOADED, RELEASE = 0x70D1C90, 0x70D1E10, 0x70D0CD0, 0x70D6590  # FUN_00164d83/16634a
OWNER, CREATE = 0x561A70, 0x1FD8210  # .text 0x657ed and 0x65877
EXISTS = 0x701E120  # native_handlers.tsv and game disassembly, five slots
REQ, INPUT, RESULT, OWNER_OUT = 0, 192, 208, 224
INIT_RESULT = bytes.fromhex('00000000ffffffff0000000000000000')  # .text 0x6582b/0x65830


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def make_request(model, forward, xyz, owner):
    x, y = map(f32, forward)
    length = f32(math.sqrt(f32(x*x + f32(y*y))))
    x, y = (f32(x/length), f32(y/length)) if math.isfinite(length) and length >= f32(.01) else (0., 1.)
    px, py, pz = xyz
    pos = (f32(x*3 + px), f32(y*3 + py), f32(pz + f32(-.9)))
    b = bytearray(192)
    struct.pack_into('<ff', b, 0x10, y, -x)
    struct.pack_into('<ff', b, 0x20, x, y)
    struct.pack_into('<ff', b, 0x34, 0., 1.)
    struct.pack_into('<ffff', b, 0x40, *pos, pos[0])
    struct.pack_into('<B', b, 0x50, 2)
    struct.pack_into('<QIQQI', b, 0x54, 0xffffffff003fffff, 0x3fffff, model, 0x1ffff, 5)
    struct.pack_into('<fI', b, 0x78, 1., owner)
    b[0x88:0x98] = b'\xff' * 16
    struct.pack_into('<Q', b, 0x98, 0xdffffffff)
    struct.pack_into('<H', b, 0xa1, 0x821)
    struct.pack_into('<H', b, 0xb8, 1)
    return (x, y), pos, bytes(b)


def oracle_args(pos, radius, model):
    xy, z = struct.unpack('<QQ', struct.pack('<ffff', *pos, 0.))
    (r,) = struct.unpack('<I', struct.pack('<f', radius))
    return [xy, z, r, model, 0]


def show(name, **args):
    print(name, json.dumps(args), flush=True)


class Probe:
    def __init__(self, rpc=None):
        self.rpc = rpc

    def tool(self, name, **args):
        show(name, **args)
        if self.rpc is None:
            return None
        reply = self.rpc('tools/call', {'name': name, 'arguments': args})
        show('reply', **reply)
        out = reply.get('result', {})
        if 'error' in reply or out.get('isError') or not out.get('content'):
            raise ValueError(f'{name} failed: {reply!r}')
        return out['content'][0]['text']

    def scratch(self, off, data):
        self.tool('scratch_write', offset=off, hex=data.hex())
        observed = self.read(off, len(data))
        if self.rpc and observed != data:
            raise ValueError(f'scratch mismatch at {off}')

    def read(self, off, n):
        reply = self.tool('scratch_read', offset=off, len=n)
        if reply is None:
            return None
        if not re.fullmatch(r'hex=[0-9a-f]{%d}' % (2*n), reply):
            raise ValueError(f'invalid scratch reply: {reply!r}')
        return bytes.fromhex(reply[4:])

    def raw(self, handler, *args):
        reply = self.tool('call_fn', handler=hex(handler), args=[hex(a) if isinstance(a, int) else a for a in args])
        if reply is None:
            return None
        if not re.fullmatch(r'rax=[0-9a-f]{16}', reply):
            raise ValueError(f'invalid call_fn reply: {reply!r}')
        return int(reply[4:], 16)

    def native(self, handler, *args):
        reply = self.tool('native_call', handler=hex(handler), args=[hex(a) if isinstance(a, int) else a for a in args])
        if reply is None:
            return None
        m = re.fullmatch(r'handler=(0x[0-9a-f]{8}) lanes=([0-9a-f]{16}(?:,[0-9a-f]{16}){3})', reply)
        if not m or int(m[1], 16) != handler:
            raise ValueError(f'invalid native reply: {reply!r}')
        return tuple(int(x, 16) for x in m[2].split(','))

    def run(self, model, manager, forward, radius, polls):
        live = self.rpc is not None
        show('inputs', model=hex(model), manager=hex(manager) if live else 'qword [0xdb000c0]',
             ped_forward=forward if live else 'float[2] at qword [0xe0dbcb0]+0x50', radius=radius)
        valid = self.native(VALID, model)
        if live and not required(valid)[0] & 1:
            raise ValueError('model check returned false')
        # If CREATE may have posted a request but we have no confirmed completion, leave
        # both the model and the scratch result alone until the game session has ended.
        sent_uncertain = False
        self.native(REQUEST, model)
        try:
            if live:
                for _ in range(polls):
                    if required(self.native(LOADED, model))[0] & 1:
                        break
                    time.sleep(.1)
                else:
                    raise ValueError('model never reported loaded')
                ped = required(self.native(PLAYER))
                if not (ped[0] or ped[1]):
                    raise ValueError('no local ped')
                coords = required(self.native(COORDS, *ped[:2], 1))
                xyz = struct.unpack('<ffff', struct.pack('<QQ', *coords[:2]))[:3]
            else:
                self.native(LOADED, model)
                show('plan', repeat_loaded_poll_up_to=polls)
                self.native(PLAYER)
                self.native(COORDS, '<ped lane0>', '<ped lane1>', 1)
                xyz = (10., 20., 30.)  # illustrative, no RPC sent
            if not all(map(math.isfinite, xyz)):
                raise ValueError('non-finite player coordinates')
            self.scratch(OWNER_OUT, bytes(4))
            self.raw(OWNER, f'@{OWNER_OUT}')
            owner_bytes = self.read(OWNER_OUT, 4)
            owner = struct.unpack('<I', required(owner_bytes))[0] if live else 0
            direction, pos, blob = make_request(model, forward, xyz, owner)
            show('derived' if live else 'dry-run example', player_xyz=xyz, direction=direction, spawn_xyz=pos, owner=hex(owner))
            oracle = oracle_args(pos, radius, model)
            before = self.native(EXISTS, *oracle)
            if live and required(before)[0] != 0:
                raise ValueError('oracle already positive; no spawn attempted')
            self.scratch(REQ, blob)
            self.scratch(INPUT, bytes(16))
            self.scratch(RESULT, INIT_RESULT)
            sent_uncertain = live
            rax = self.raw(CREATE, manager if live else '<manager>', f'@{REQ}', 0, f'@{INPUT}', f'@{RESULT}')
            if live:
                rax = required(rax)
                status = (rax & 0x7fffffff) - (rax & 0x80000000)
                show('enqueue', ticket=hex(rax & 0xffffffff), signed_eax=status)
                if status < 0:
                    sent_uncertain = False
                    raise ValueError('enqueue refused')
                # Mirror the menu's post-call ticket dword, without clobbering game-written bytes.
                self.tool('scratch_write', offset=RESULT + 4, hex=struct.pack('<I', status).hex())
                for _ in range(polls):
                    result = required(self.read(RESULT, 16))
                    object_id, ticket, built = struct.unpack_from('<IIB', result)
                    show('result', pool_id=hex(object_id), ticket=hex(ticket), built=built)
                    after = required(self.native(EXISTS, *oracle))
                    if built and object_id and ticket == status and after[0] == 1:
                        sent_uncertain = False
                        show('verified', oracle_transition=[0, 1], pool_id=hex(object_id))
                        return
                    time.sleep(.1)
                raise ValueError('no confirmed spawn before deadline; keep scratch reserved until game restart')
            show('plan', write_ticket_to=RESULT+4, repeat_result_and_oracle_up_to=polls,
                 success='built != 0, pool id != 0, oracle transitions 0 to 1')
            self.read(RESULT, 16)
            self.native(EXISTS, *oracle)
        finally:
            if not sent_uncertain:
                self.native(RELEASE, model)
            else:
                show('warning', note='unknown completion; do not retry or reuse this scratch buffer in this game session')


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--model', required=True, type=lambda s: int(s, 0))
    p.add_argument('--radius', type=float, default=3.)
    p.add_argument('--polls', type=int, default=40)
    p.add_argument('--live', action='store_true', help='send exactly one CREATE call')
    p.add_argument('--stack-abi-verified', action='store_true', help='confirm deployed call_fn includes the zero stack area in INTEGRATION.md')
    p.add_argument('--manager', type=lambda s: int(s, 0), help='current qword from [0xdb000c0], not the address of the global')
    p.add_argument('--forward', type=float, nargs=2, metavar=('X', 'Y'), help='current raw x/y at local ped +0x50')
    a = p.parse_args(argv)
    if not 0 < a.model < 1 << 64 or not 0 < a.radius <= 100 or not 1 <= a.polls <= 181:
        p.error('model, radius or poll bound out of range')
    if a.live and (not a.stack_abi_verified or a.manager is None or a.manager & 7
                   or not 0x10000 <= a.manager < 0x800000000000 or a.forward is None):
        p.error('live needs the patched call_fn, current --manager and --forward; see INTEGRATION.md')
    if a.forward and not all(math.isfinite(v) and abs(v) <= 1e6 for v in a.forward):
        p.error('invalid direction')
    if a.live:
        from teleport import _rpc
    else:
        _rpc = None
        show('dry run', warning='no RPC; coordinates and owner below are examples')
    try:
        Probe(_rpc).run(a.model, a.manager, a.forward or (3., 4.), a.radius, a.polls)
    except (ValueError, OSError) as exc:
        print(f'probe: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
