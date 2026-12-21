"""Loopback-only ps5debug-NG stand-in for testing LeonidaLoader without a PS5.

The real loader connects to 127.0.0.1:744 and speaks the ps5debug-NG wire protocol:
a 12-byte header {uint32 magic=0xFFAABBCC; uint32 cmd; uint32 datalen} followed by a
fixed packed body.  Status words on the wire are the raw bit-pair-swapped values
(CMD_SUCCESS compares as 0x80000000 in main.c).  This module implements the commands
main.c uses (read/write/protect/alloc/alloc_hinted) plus proc-list, nop and debug-attach,
over a file-backed mmap region store.  It never touches a real process, host memory
or executable pages.

Standalone use:
    python3 tools/mockconsole/mock_ps5debug.py --port 744 --memory-file /tmp/mock.mem
"""

from contextlib import contextmanager
import argparse
import mmap
import socket
import struct
import sys
import tempfile
import threading

PACKET_MAGIC = 0xFFAABBCC
# Values as they appear on the wire (ps5debug's net_send_int32 bit-pair swap applied).
CMD_SUCCESS = 0x80000000
CMD_ERROR = 0xF0000001
CMD_TOO_MUCH_DATA = 0xF0000002
CMD_DATA_NULL = 0xF0000003
CMD_ALREADY_DEBUG = 0xF0000004
CMD_INVALID_INDEX = 0xF0000005

OK = CMD_SUCCESS
ERROR = CMD_ERROR
TOO_MUCH_DATA = CMD_TOO_MUCH_DATA
DATA_NULL = CMD_DATA_NULL

CMD_PROC_LIST = 0xBDAA0001
CMD_PROC_READ = 0xBDAA0002
CMD_PROC_WRITE = 0xBDAA0003
CMD_PROC_PROTECT = 0xBDAA0008
CMD_PROC_ALLOC = 0xBDAA000B
CMD_PROC_ALLOC_HINTED = 0xBDAA000E
CMD_PROC_NOP = 0xBDAACC06
CMD_DEBUG_ATTACH = 0xBDBB0001

PROC_LIST = CMD_PROC_LIST
READ = CMD_PROC_READ
WRITE = CMD_PROC_WRITE
PROTECT = CMD_PROC_PROTECT
ALLOC = CMD_PROC_ALLOC
HINTED = CMD_PROC_ALLOC_HINTED
NOP = CMD_PROC_NOP
ATTACH = CMD_DEBUG_ATTACH

PAGE = 0x4000  # PS5 kernel page used by CMD_PROC_PROTECT
PID = 4242
MAX_BODY = 0x100000  # ps5debug rejects header datalen > 1 MiB

# Fixture addresses are deliberately non-canonical tokens: never host or console addresses.
# The first page stands in for the game's hook-slot page; allocations grow below CTRL.
# main.c hints the libc heap at CTRL_ADDR + 0x1000000 and the control page at CTRL_ADDR.
SLOTS = 0xABCD000100000000
IMAGE = SLOTS + PAGE
CTRL = SLOTS + 0x800000
HEAP_HINT = CTRL + 0x1000000
ARENA_END = HEAP_HINT + 0x100000

# Request body layouts (packed, little-endian).
FORMATS = {
    PROC_LIST: '',
    READ: '<IQI',
    WRITE: '<IQI',
    PROTECT: '<IQII',
    ALLOC: '<II',
    HINTED: '<IQI',
    NOP: '',
    ATTACH: '<II',
}


@contextmanager
def loopback():
    """An ephemeral connected loopback pair, for socket-level tests."""
    with socket.socket() as listener, socket.socket() as client:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        client.connect(listener.getsockname())
        server, peer = listener.accept()
        listener.close()
        with server:
            if peer != client.getsockname():
                raise RuntimeError('unexpected loopback peer')
            for sock in (client, server):
                sock.settimeout(5)
                sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            yield client, server


def receive(sock, size):
    """Read exactly size bytes."""
    data = bytearray()
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            raise EOFError('truncated packet')
        data.extend(chunk)
    return bytes(data)


class Memory:
    """File-backed mmap region store keyed by fixture virtual address."""

    def __init__(self, path=None):
        self.path = path
        self.file = (open(path, 'w+b') if path else tempfile.TemporaryFile())
        self.regions = {}
        self._next_offset = 0

    def add(self, addr, size):
        if addr in self.regions:
            raise KeyError(f'region already mapped at 0x{addr:x}')
        gran = mmap.ALLOCATIONGRANULARITY
        offset = (self._next_offset + gran - 1) // gran * gran
        self._next_offset = offset + size
        # Grow the backing file to cover this region; mmap offsets must be page aligned.
        self.file.seek(offset + size - 1)
        self.file.write(b'\0')
        self.file.flush()
        self.regions[addr] = mmap.mmap(self.file.fileno(), size, offset=offset)

    def close(self):
        for mem in list(self.regions.values()):
            try:
                mem.close()
            except (BufferError, ValueError):
                pass
        self.regions.clear()
        try:
            self.file.close()
        except ValueError:
            pass


class Console:
    """Protocol state machine and mock process memory."""

    def __init__(self, pid=PID, memory_path=None, processes=None, log=None):
        self.pid = pid
        self.memory = Memory(memory_path)
        self.regions = self.memory.regions
        self.memory.add(SLOTS, PAGE)
        self.writable = {SLOTS}
        self.next_free = IMAGE
        self.events = []    # successful commands: (cmd, addr, size)
        self.requests = []  # every request: dict(conn, cmd, length, status, addr, size)
        self.connection_errors = []
        self.log = log
        self.processes = tuple(processes or ((103, b'eboot.bin'), (pid, b'eboot.bin'), (9001, b'other')))

    def close(self):
        self.memory.close()

    def process_list(self):
        """sysctl KERN_PROC_PROC-style blob used by the host fixture (main.c uses sysctl)."""
        return b''.join(struct.pack('<ii24s', 32, pid, name) for pid, name in self.processes)

    def allocate(self, addr, size):
        if not size or addr % PAGE:
            return None
        size = (size + PAGE - 1) // PAGE * PAGE
        if addr < IMAGE or addr + size > ARENA_END:
            return None
        if any(addr < base + len(mem) and base < addr + size for base, mem in self.regions.items()):
            return None
        self.memory.add(addr, size)
        if addr == self.next_free:
            self.next_free += size
        return addr

    def span(self, addr, size):
        for base, mem in self.regions.items():
            if size > 0 and base <= addr and addr + size <= base + len(mem):
                return memoryview(mem)[addr - base:addr - base + size]
        return None

    def _mapped(self, addr, size):
        return size > 0 and any(
            base <= addr and addr + size <= base + len(mem) for base, mem in self.regions.items())

    def _writable(self, addr, size):
        if not self._mapped(addr, size):
            return False
        start = addr - addr % PAGE
        end = (addr + size + PAGE - 1) & ~(PAGE - 1)
        return all(page in self.writable for page in range(start, end, PAGE))

    def _record(self, req):
        self.requests.append(req)
        if self.log:
            try:
                self.log(req)
            except Exception:
                pass

    def step(self, sock, conn_id=0):
        """Handle one packet. Returns True to keep the connection open, False to close it."""
        magic, cmd, length = struct.unpack('<III', receive(sock, 12))
        req = {'conn': conn_id, 'cmd': cmd, 'length': length, 'status': None, 'addr': None, 'size': None}

        if magic != PACKET_MAGIC:
            req['status'] = 'bad_magic'
            self._record(req)
            sock.sendall(struct.pack('<I', ERROR))
            return False  # framing is lost; close like a malformed peer connection
        if length > MAX_BODY:
            req['status'] = TOO_MUCH_DATA
            self._record(req)
            sock.sendall(struct.pack('<I', TOO_MUCH_DATA))
            return False

        body = receive(sock, length) if length else b''
        expected = FORMATS.get(cmd)
        if expected is None:
            req['status'] = ERROR
            self._record(req)
            sock.sendall(struct.pack('<I', ERROR))
            return True
        if length != struct.calcsize(expected):
            req['status'] = DATA_NULL
            self._record(req)
            sock.sendall(struct.pack('<I', DATA_NULL))
            return True

        fields = struct.unpack(expected, body) if expected else ()
        addr = None
        size = None
        status = OK
        payload = b''

        if cmd == PROC_LIST:
            entries = b''.join(struct.pack('<32si', name[:31], pid) for pid, name in self.processes)
            payload = struct.pack('<I', len(self.processes)) + entries
            addr, size = 0, len(self.processes)

        elif cmd == NOP:
            pass

        elif cmd == ATTACH:
            pid, client_ip = fields
            addr, size = pid, client_ip
            # The mock records the attach and answers OK; it never ptraces or opens port 755.
            if pid != self.pid:
                status = ERROR

        elif cmd == READ:
            pid, addr, size = fields
            if pid != self.pid:
                status = ERROR
            else:
                mem = self.span(addr, size)
                if mem is None:
                    status = ERROR
                else:
                    payload = bytes(mem)

        elif cmd == WRITE:
            pid, addr, size = fields
            # main.c dbg_write() expects: status (OK) -> raw bytes -> final status.
            if pid != self.pid or not self._writable(addr, size):
                status = ERROR
                req.update(status=status, addr=addr, size=size)
                self._record(req)
                sock.sendall(struct.pack('<I', status))
                return True
            sock.sendall(struct.pack('<I', OK))  # ready for the data phase
            data = receive(sock, size)
            mem = self.span(addr, size)
            if mem is None:
                raise RuntimeError('mapped span vanished during write')
            mem[:] = data
            sock.sendall(struct.pack('<I', OK))  # committed
            req.update(status=OK, addr=addr, size=size)
            self._record(req)
            self.events.append((cmd, addr, size))
            return True

        elif cmd == PROTECT:
            pid, addr, size, prot = fields
            if (pid != self.pid or addr % PAGE or size <= 0 or size % PAGE or
                    prot & ~0x7 or not self._mapped(addr, size)):
                status = ERROR
            else:
                pages = range(addr, addr + size, PAGE)
                if prot & 0x2:
                    self.writable.update(pages)
                else:
                    self.writable.difference_update(pages)

        elif cmd == ALLOC:
            pid, size = fields
            if pid != self.pid:
                status = ERROR
            else:
                candidate = self.next_free
                got = self.allocate(candidate, size)
                if got is None:
                    status = ERROR
                else:
                    addr = got
                    payload = struct.pack('<Q', got)

        elif cmd == HINTED:
            pid, hint, size = fields
            addr = hint
            # main.c dbg_alloc_hinted() reads the 8-byte response even when status is an error.
            if pid != self.pid:
                status = ERROR
                payload = bytes(8)
            else:
                got = self.allocate(hint, size)
                if got is None:
                    status = ERROR
                    payload = bytes(8)
                else:
                    addr = got
                    payload = struct.pack('<Q', got)

        else:  # pragma: no cover - guarded by FORMATS above
            status = ERROR

        req.update(status=status, addr=addr, size=size)
        self._record(req)
        sock.sendall(struct.pack('<I', status) + payload)
        if status == OK:
            self.events.append((cmd, addr, size))
        return True

    def serve_connection(self, sock, conn_id=0):
        while True:
            try:
                if not self.step(sock, conn_id):
                    return
            except EOFError:
                return


class Server:
    """Minimal single-connection-at-a-time TCP server speaking the mock protocol."""

    def __init__(self, console=None, host='127.0.0.1', port=744, timeout=5.0):
        self.console = console or Console()
        self.host = host
        self.timeout = timeout
        self.listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try:
            self.listener.bind((host, port))
            self.listener.listen(8)
        except OSError:
            self.listener.close()
            raise
        self.port = self.listener.getsockname()[1]
        self.address = (host, self.port)
        self.connections = 0
        self._stop = threading.Event()
        self._thread = None

    def start(self):
        self._thread = threading.Thread(target=self.serve_forever, name='mock-ps5debug', daemon=True)
        self._thread.start()
        return self

    def serve_forever(self):
        self.listener.settimeout(0.2)
        while not self._stop.is_set():
            try:
                conn, _peer = self.listener.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            self.connections += 1
            conn_id = self.connections
            with conn:
                conn.settimeout(self.timeout)
                conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                try:
                    self.console.serve_connection(conn, conn_id)
                except (EOFError, socket.timeout, ConnectionResetError, BrokenPipeError) as exc:
                    self.console.connection_errors.append((conn_id, repr(exc)))

    def stop(self):
        self._stop.set()
        try:
            self.listener.close()
        except OSError:
            pass
        if self._thread is not None:
            self._thread.join(timeout=5)
            self._thread = None

    def __enter__(self):
        return self.start()

    def __exit__(self, *exc):
        self.stop()
        return False


def _print_request(req):
    print(f"conn={req['conn']} cmd=0x{req['cmd']:08X} len={req['length']} "
          f"status={req['status'] if isinstance(req['status'], str) else hex(req['status'] or 0)} "
          f"addr={hex(req['addr']) if req['addr'] is not None else '-'} "
          f"size={req['size'] if req['size'] is not None else '-'}", flush=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description='Mock ps5debug-NG server for LeonidaLoader tests')
    parser.add_argument('--host', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=744)
    parser.add_argument('--pid', type=int, default=PID)
    parser.add_argument('--memory-file', default=None, help='back the mock memory regions with this file')
    parser.add_argument('--timeout', type=float, default=30.0)
    parser.add_argument('--quiet', action='store_true')
    args = parser.parse_args(argv)

    console = Console(pid=args.pid, memory_path=args.memory_file,
                      log=None if args.quiet else _print_request)
    server = Server(console, host=args.host, port=args.port, timeout=args.timeout)
    print(f'mock ps5debug listening on {server.host}:{server.port}',
          f'(memory={args.memory_file or "anonymous mmap"})', flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.stop()
        console.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())
