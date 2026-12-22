"""Offline loader protocol / mock-console tests.

Run with: python3 -B tools/mockconsole/test_mockconsole.py
"""

import json
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import tempfile
import time
import unittest

import mock_ps5debug as dbg

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LOADER = ROOT / 'LeonidaLoader/source'
MENU = ROOT / 'LeonidaMenu/src'
CHUNK = 65536
HEAP_SIZE = 576 * 1024
BOX = dbg.IMAGE + CHUNK
BOX_SIZE = 24 + 2 * 4096 + 2 * 16384
IMAGE_SIZE = CHUNK + BOX_SIZE + 1
OL_RPC_MAGIC = 0x3158424350524C4F  # "OLRPCBX1": 'OLRP' low, 'CBX1' high
NONCE = '1234567890abcdef' * 2
REQUEST = json.dumps({'jsonrpc': '2.0', 'id': 42, 'method': 'tools/call',
                      'params': {'name': 'menu_status', 'arguments': {'nonce': NONCE}}})


def recv_u32(sock):
    return struct.unpack('<I', dbg.receive(sock, 4))[0]


def recv_u64(sock):
    return struct.unpack('<Q', dbg.receive(sock, 8))[0]


def packet(cmd, body=b''):
    return struct.pack('<III', dbg.PACKET_MAGIC, cmd, len(body)) + body


def loader_fragment():
    """Use production definitions verbatim, but never include PS5 addresses or platform code."""
    source = (LOADER / 'main.c').read_text()

    def one(pattern):
        matches = list(re.finditer(pattern, source, re.MULTILINE | re.DOTALL))
        if len(matches) != 1:
            raise ValueError(f'expected one definition in main.c for {pattern}, found {len(matches)}')
        return matches[0].group()

    parts = [one(r'^#define PACKET_MAGIC .*?^struct cmd_proc_alloc_hinted_packet \{.*?^\} [^\n]+;'),
             one(r'^#define PS5_PAGE_SIZE [^\n]+'),
             one(r'^#define LIBC_HEAP_SIZE [^\n]+'),
             f'_Static_assert(LIBC_HEAP_SIZE == {HEAP_SIZE}, "update the mock heap fixture");']
    for name in ('send_all', 'recv_all', 'send_cmd', 'recv_status_ok', 'dbg_status', 'dbg_read',
                 'dbg_write', 'dbg_write_image', 'dbg_protect', 'dbg_protect_range', 'dbg_alloc',
                 'dbg_alloc_hinted', 'rd64', 'find_eboot_pid', 'slots_good', 'bridge_rd', 'bridge_wr'):
        parts.append(one(rf'^static \w+ {name}\([^;\n]*\)\s*\{{.*?^\}}'))
    return '\n'.join(parts) + '\n'


def build(directory):
    (directory / 'loader.inc').write_text(loader_fragment())
    exe = directory / 'host'
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-DOL_TICK_RPC', '-I', directory,
                    '-I', LOADER, '-I', MENU, HERE / 'host.c', LOADER / 'bridge.c',
                    MENU / 'menu_lifecycle.c', MENU / 'tick_rpc.c', MENU / 'mcp_protocol.c',
                    MENU.parent / 'tests/mcp_host_stub.c', '-o', exe], check=True, timeout=60)
    return exe


class Client:
    """Client that sends the same wire packets main.c sends, one command at a time."""

    def __init__(self, sock):
        self.sock = sock
        self.sock.settimeout(10)

    def status(self):
        return recv_u32(self.sock)

    def send(self, cmd, body=b''):
        self.sock.sendall(packet(cmd, body))

    def read(self, pid, addr, size):
        self.send(dbg.READ, struct.pack('<IQI', pid, addr, size))
        status = self.status()
        return status, (dbg.receive(self.sock, size) if status == dbg.OK else b'')

    def write(self, pid, addr, data):
        body = struct.pack('<IQI', pid, addr, len(data))
        self.sock.sendall(packet(dbg.WRITE, body))
        status = self.status()
        if status != dbg.OK:
            return status
        self.sock.sendall(data)
        return self.status()

    def protect(self, pid, addr, size, prot=7):
        self.send(dbg.PROTECT, struct.pack('<IQII', pid, addr, size, prot))
        return self.status()

    def alloc(self, pid, size):
        self.send(dbg.ALLOC, struct.pack('<II', pid, size))
        status = self.status()
        return status, (recv_u64(self.sock) if status == dbg.OK else 0)

    def hinted(self, pid, hint, size):
        self.send(dbg.HINTED, struct.pack('<IQI', pid, hint, size))
        status = self.status()
        return status, recv_u64(self.sock)


class Wire(unittest.TestCase):
    def setUp(self):
        self.console = dbg.Console()
        self.addCleanup(self.console.close)

    def test_fragmented_header_and_denials(self):
        console = self.console
        with dbg.loopback() as (client, server):
            def request(cmd, body):
                raw = packet(cmd, body)
                client.sendall(raw[:5])
                client.sendall(raw[5:])
                self.assertTrue(console.step(server))
                return recv_u32(client)

            page = dbg.PAGE
            pid = dbg.PID
            self.assertEqual(request(dbg.ALLOC, struct.pack('<II', 1, page)), dbg.ERROR)
            self.assertEqual(request(dbg.ALLOC, struct.pack('<II', pid, page)), dbg.OK)
            addr = recv_u64(client)
            self.assertEqual(addr, dbg.IMAGE)
            self.assertEqual(request(dbg.WRITE, struct.pack('<IQI', pid, addr, 1)), dbg.ERROR)
            self.assertEqual(request(dbg.PROTECT, struct.pack('<IQII', pid, addr + 1, page, 7)), dbg.ERROR)
            self.assertEqual(request(dbg.READ, struct.pack('<IQI', pid, addr + page - 1, 2)), dbg.ERROR)
            self.assertEqual(request(dbg.HINTED, struct.pack('<IQI', pid, addr, page)), dbg.ERROR)
            self.assertEqual(dbg.receive(client, 8), bytes(8))  # even on hinted failure
            self.assertEqual(request(dbg.READ, struct.pack('<IQI', pid, addr, 1)), dbg.OK)
            self.assertEqual(dbg.receive(client, 1), b'\0')

    def test_write_two_phase_protect_and_error_codes(self):
        console = self.console
        with dbg.loopback() as (client, server):
            pid = dbg.PID
            client.sendall(packet(dbg.ALLOC, struct.pack('<II', pid, dbg.PAGE)))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)
            addr = recv_u64(client)

            # The allocated page stays read-only in the mock until CMD_PROC_PROTECT (prot 7).
            self.assertEqual(console._writable(addr, 4), False)
            client.sendall(packet(dbg.WRITE, struct.pack('<IQI', pid, addr, 5)))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.ERROR)

            client.sendall(packet(dbg.PROTECT, struct.pack('<IQII', pid, addr, dbg.PAGE, 7)))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)
            self.assertTrue(console._writable(addr, 4))

            client.sendall(packet(dbg.WRITE, struct.pack('<IQI', pid, addr, 5)) + b'hello')
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)  # ready status (before data)
            self.assertEqual(recv_u32(client), dbg.OK)  # committed status

            client.sendall(packet(dbg.READ, struct.pack('<IQI', pid, addr, 5)))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)
            self.assertEqual(dbg.receive(client, 5), b'hello')

            # unknown command returns CMD_ERROR, bad body length returns CMD_DATA_NULL
            client.sendall(packet(0xBDAA0009, b''))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.ERROR)
            client.sendall(packet(dbg.READ, b'\0' * 4))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.DATA_NULL)
            self.assertEqual(console.requests[-1]['status'], dbg.DATA_NULL)

            # malformed framing closes the connection after a status
            client.sendall(struct.pack('<III', 0xDEADBEEF, dbg.READ, 0))
            self.assertFalse(console.step(server))
            self.assertEqual(recv_u32(client), dbg.ERROR)
            self.assertEqual(console.requests[-1]['status'], 'bad_magic')

            client.sendall(struct.pack('<III', dbg.PACKET_MAGIC, dbg.READ, dbg.MAX_BODY + 1))
            self.assertFalse(console.step(server))
            self.assertEqual(recv_u32(client), dbg.TOO_MUCH_DATA)

    def test_backed_memory_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, 'mock.mem')
            console = dbg.Console(memory_path=path)
            try:
                self.assertIsNotNone(console.allocate(dbg.IMAGE, dbg.PAGE))
                self.assertGreaterEqual(os.path.getsize(path), dbg.PAGE)
                self.assertIsNotNone(console.span(dbg.IMAGE, 4))
            finally:
                console.close()

    def test_process_list_attach_and_nop(self):
        console = self.console
        with dbg.loopback() as (client, server):
            client.sendall(packet(dbg.PROC_LIST))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)
            count = recv_u32(client)
            self.assertEqual(count, len(console.processes))
            parsed = []
            for _ in range(count):
                entry = dbg.receive(client, 36)
                name, pid = struct.unpack('<32si', entry)
                parsed.append((pid, name.rstrip(b'\0')))
            self.assertIn((dbg.PID, b'eboot.bin'), parsed)

            client.sendall(packet(dbg.NOP))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)

            client.sendall(packet(dbg.ATTACH, struct.pack('<II', dbg.PID, 0)))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.OK)

            client.sendall(packet(dbg.ATTACH, struct.pack('<II', 1, 0)))
            self.assertTrue(console.step(server))
            self.assertEqual(recv_u32(client), dbg.ERROR)


class Port744(unittest.TestCase):
    def start_server(self, console):
        try:
            return dbg.Server(console, port=744)
        except OSError as exc:
            raise unittest.SkipTest(f'cannot bind 127.0.0.1:744 here ({exc}); '
                                    'on Linux run: sudo sysctl -w net.ipv4.ip_unprivileged_port_start=744')

    def test_server_answers_on_127_0_0_1_744(self):
        console = dbg.Console()
        self.addCleanup(console.close)
        server = self.start_server(console)
        self.addCleanup(server.stop)
        self.assertEqual(server.port, 744)
        server.start()
        with socket.create_connection(('127.0.0.1', 744), timeout=5) as sock:
            client = Client(sock)
            status, addr = client.alloc(dbg.PID, dbg.PAGE)
            self.assertEqual(status, dbg.OK)
            self.assertEqual(addr, dbg.IMAGE)
            self.assertEqual(client.protect(dbg.PID, addr, dbg.PAGE, 7), dbg.OK)
            self.assertEqual(client.write(dbg.PID, addr, b'L3+SQ'), dbg.OK)
            status, data = client.read(dbg.PID, addr, 5)
            self.assertEqual((status, data), (dbg.OK, b'L3+SQ'))
        self.assertGreaterEqual(server.connections, 1)
        self.assertIn(dbg.ALLOC, [cmd for cmd, _, _ in console.events])


class Loader(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build_dir = tempfile.TemporaryDirectory()
        cls.addClassCleanup(build_dir.cleanup)
        cls.host = build(Path(build_dir.name))

    def run_host(self, console, expected=0, connect=False, port=0):
        server = None
        with tempfile.TemporaryDirectory() as tmp, dbg.loopback() as (loop_client, loop_server):
            directory = Path(tmp)
            (directory / 'request').write_text(REQUEST)
            (directory / 'processes').write_bytes(console.process_list())
            if connect:
                try:
                    server = dbg.Server(console, port=port)
                except OSError as exc:
                    raise unittest.SkipTest(f'cannot bind 127.0.0.1:{port} ({exc})')
                server.start()
                cmd = [self.host, '--connect', '127.0.0.1', str(server.port)]
                stdin = subprocess.DEVNULL
            else:
                loop_client.setblocking(True)
                cmd = [self.host]
                stdin = loop_client
            with subprocess.Popen(cmd, cwd=tmp, stdin=stdin, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE) as worker:
                if connect:
                    try:
                        out, err = worker.communicate(timeout=10)
                    finally:
                        time.sleep(0.05)
                        server.stop()
                else:
                    loop_client.close()
                    try:
                        while loop_server.recv(1, socket.MSG_PEEK) and console.step(loop_server):
                            pass
                        out, err = worker.communicate(timeout=10)
                    except subprocess.TimeoutExpired:
                        worker.kill()
                        out, err = worker.communicate()
                        self.fail(f'host timed out; events={console.events} stderr={err!r}')
            self.assertEqual(worker.returncode, expected,
                             f'host exit {worker.returncode}, events={console.events}, stderr={err!r}')
            response = directory / 'response'
            if expected:
                self.assertFalse(response.exists())
                return None
            self.assertTrue(response.is_file(), 'bridge published no response')
            return json.loads(response.read_bytes())

    def test_image_slots_and_tick_round_trip(self):
        console = dbg.Console()
        self.addCleanup(console.close)
        reply = self.run_host(console)
        self.assertEqual(reply['id'], 42)
        self.assertEqual(reply['result']['content'][0]['text'],
                         f'menu_ready=true nonce={NONCE} session={NONCE} tick=1')
        self.assertEqual(console.regions[dbg.IMAGE][:CHUNK], bytes(range(256)) * 256)
        self.assertEqual(console.regions[dbg.IMAGE][IMAGE_SIZE - 1], 0xA5)
        self.assertEqual(struct.unpack_from('<Q', console.regions[dbg.CTRL]), (dbg.IMAGE,))
        self.assertEqual(struct.unpack_from('<QQ8s', console.regions[dbg.SLOTS]),
                         (dbg.IMAGE + 0x20, dbg.IMAGE + 0x30, b'lockhook'))
        magic, = struct.unpack_from('<Q', console.regions[dbg.IMAGE], CHUNK)
        self.assertEqual(magic, OL_RPC_MAGIC)
        self.assertEqual(magic & 0xffffffff, 0x50524C4F)  # 'OLRP'
        self.assertEqual(magic >> 32, 0x31584243)         # 'CBX1'
        box = console.span(BOX, BOX_SIZE)
        self.assertEqual(bytes(box[:8]), b'OLRPCBX1')
        self.assertEqual(struct.unpack_from('<I', box, 8), (0,))  # back to EMPTY
        self.assertEqual(bytes(box[24:24 + len(REQUEST) + 1]), REQUEST.encode() + b'\0')

        kinds = [cmd for cmd, _, _ in console.events]
        # Step order: alloc(image), alloc_hinted(ctrl), protect pages, image write, slot writes, mailbox.
        self.assertEqual(kinds[:2], [dbg.ALLOC, dbg.HINTED])
        self.assertEqual(kinds[2:10], [dbg.PROTECT] * 8)
        self.assertEqual(kinds[10:12], [dbg.WRITE, dbg.WRITE])
        writes = [(addr, n) for cmd, addr, n in console.events if cmd == dbg.WRITE]
        self.assertEqual(writes, [
            (dbg.IMAGE, CHUNK), (BOX, BOX_SIZE + 1),
            (dbg.CTRL, 8), (dbg.SLOTS, 8), (dbg.SLOTS + 8, 8), (dbg.SLOTS + 16, 8),
            (BOX + 24, len(REQUEST) + 1), (BOX + 16, 4), (BOX + 8, 4),  # input, kind, PENDING
            (BOX, BOX_SIZE), (BOX + 8, 4),  # host tick snapshot, EMPTY
        ])

    def test_host_over_tcp_port_744(self):
        console = dbg.Console()
        self.addCleanup(console.close)
        reply = self.run_host(console, connect=True, port=744)
        self.assertEqual(reply['id'], 42)
        self.assertEqual(struct.unpack_from('<QQ8s', console.regions[dbg.SLOTS]),
                         (dbg.IMAGE + 0x20, dbg.IMAGE + 0x30, b'lockhook'))
        self.assertIn(dbg.WRITE, [cmd for cmd, _, _ in console.events])

    def test_full_chain_packet_order_from_main_c(self):
        console = dbg.Console()
        self.addCleanup(console.close)
        image_size = 0x290000
        pid = dbg.PID
        with dbg.Server(console, port=0) as server:
            with socket.create_connection(server.address, timeout=5) as sock:
                client = Client(sock)
                tramp_s, tramp = client.alloc(pid, 0x4000)
                ext_s, ext = client.alloc(pid, 0x10000)
                region_size = image_size + HEAP_SIZE
                img_s, image = client.alloc(pid, region_size)
                ctrl_s, ctrl = client.hinted(pid, dbg.CTRL, dbg.PAGE)
                self.assertEqual((tramp_s, ext_s, img_s, ctrl_s), (dbg.OK,) * 4)
                self.assertEqual((tramp, ext, image, ctrl),
                                 (dbg.IMAGE, dbg.IMAGE + 0x4000, dbg.IMAGE + 0x14000, dbg.CTRL))

                # Protect the combined image/heap, control page and trampoline before writing.
                for at, length in ((image, region_size), (ctrl, dbg.PAGE), (tramp, dbg.PAGE)):
                    for page in range(at, at + length, dbg.PAGE):
                        self.assertEqual(client.protect(pid, page, dbg.PAGE, 7), dbg.OK)

                image_bytes = bytearray((i * 7) & 0xff for i in range(image_size))
                struct.pack_into('<Q', image_bytes, CHUNK, OL_RPC_MAGIC)
                for off in range(0, image_size, CHUNK):
                    chunk = bytes(image_bytes[off:off + CHUNK])
                    self.assertEqual(client.write(pid, image + off, chunk), dbg.OK)
                self.assertEqual(console.regions[image][:image_size], bytes(image_bytes))

                # Mailbox magic/readback at the menu symbol offset (fixture: CHUNK).
                st, magic_bytes = client.read(pid, image + CHUNK, 8)
                self.assertEqual((st, struct.unpack('<Q', magic_bytes)[0]), (dbg.OK, OL_RPC_MAGIC))

                pad, acq = image + 0x20, image + 0x30
                self.assertEqual(client.write(pid, dbg.SLOTS, struct.pack('<Q', pad)), dbg.OK)
                self.assertEqual(client.write(pid, dbg.SLOTS + 8, struct.pack('<Q', acq)), dbg.OK)
                self.assertEqual(client.write(pid, dbg.SLOTS + 16, b'lockhook'), dbg.OK)
                st, slots = client.read(pid, dbg.SLOTS, 24)
                self.assertEqual((st, slots), (dbg.OK, struct.pack('<QQ8s', pad, acq, b'lockhook')))

                # Mailbox request: input, kind=MCP, state=PENDING (same writes as bridge.c).
                box = image + CHUNK
                self.assertEqual(client.write(pid, box + 24, REQUEST.encode() + b'\0'), dbg.OK)
                self.assertEqual(client.write(pid, box + 16, struct.pack('<I', 0)), dbg.OK)
                self.assertEqual(client.write(pid, box + 8, struct.pack('<I', 2)), dbg.OK)
                st, state = client.read(pid, box + 8, 4)
                self.assertEqual((st, struct.unpack('<I', state)[0]), (dbg.OK, 2))

        ok_reqs = [r for r in console.requests if r['status'] == dbg.OK]
        cmds = [r['cmd'] for r in ok_reqs]
        self.assertEqual(cmds[:4], [dbg.ALLOC] * 3 + [dbg.HINTED])
        self.assertEqual(ok_reqs[2]['size'], region_size)
        self.assertEqual(ok_reqs[3]['addr'], dbg.CTRL)
        self.assertEqual(len(console.regions[image]), region_size)
        self.assertEqual(console.regions[image][image_size:], bytes(HEAP_SIZE))
        pages = region_size // dbg.PAGE + 2  # control and trampoline
        self.assertEqual(cmds.count(dbg.PROTECT), pages)
        first_write = cmds.index(dbg.WRITE)
        self.assertEqual(cmds[4:first_write], [dbg.PROTECT] * pages)
        writes = [r for r in ok_reqs if r['cmd'] == dbg.WRITE]
        self.assertEqual(writes[0]['addr'], image)
        self.assertEqual(writes[1]['addr'], image + CHUNK)
        self.assertEqual([w['addr'] for w in writes[41:44]], [dbg.SLOTS, dbg.SLOTS + 8, dbg.SLOTS + 16])
        self.assertEqual([w['addr'] for w in writes[44:47]],
                         [box + 24, box + 16, box + 8])


if __name__ == '__main__':
    unittest.main(verbosity=2)
