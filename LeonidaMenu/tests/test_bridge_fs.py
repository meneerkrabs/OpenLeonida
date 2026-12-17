"""Loader-side file service: a menu frame in ol_rpc_box.fs_req is served by ol_bridge_step (LeonidaLoader/source/bridge.c).
The worker is a host process that owns the mailbox; its file-service root is argv[2] (default argv[1]); the loader prefixes
every requested path with that root."""
import pathlib, subprocess, tempfile, unittest
M = pathlib.Path(__file__).resolve().parents[1]; L = M.parent / 'LeonidaLoader'
FS_RESP, PENDING, DONE = 2, 2, 4
CC = ['cc', '-std=c17', '-Wall', '-Werror', '-Wno-unused-function', '-I' + str(M / 'src'), '-I' + str(L / 'source')]
def build(d):
    src = L / 'source/bridge.c'; assert src.exists(), 'no loader bridge'
    assert 'OL_RPC_FS_REQ' in src.read_text(), 'bridge does not serve file requests'
    exe = d / 'w'
    subprocess.run(CC + [str(M / 'tests/bridge_fs_worker.c'), str(src), '-o', str(exe)], check=True)
    return exe
def driver(exe, *args):
    """one line per command; reply() reads back the frame the loader left in fs_resp"""
    w = subprocess.Popen([str(exe), *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def do(c): w.stdin.write(c + '\n'); w.stdin.flush(); return w.stdout.readline().rstrip('\n')
    def go(c):
        """post a file request and run one loader step: the request is served by that step (result 0)"""
        r = do(c); assert r == '0', (c, r)
    def reply():
        """(state, kind, length, header, payload bytes)"""
        st, kind, ln, rest = do('show').split(' ', 3)
        hdr, _, hexed = rest.partition(' ')
        return int(st), int(kind), int(ln), hdr, bytes.fromhex(hexed) if hexed else b''
    def answered(hdr, payload=b''):
        """the request was answered: fs_resp holds a DONE file-service frame with exactly this header and payload"""
        st, kind, ln, got, data = reply()
        assert (st, kind) == (DONE, FS_RESP), got
        assert got == hdr, (got, hdr); assert data == payload, (data, payload)
        assert ln == 4 + len(hdr) + len(payload), 'length field must count the whole frame'
    return w, do, go, reply, answered
def close(w): w.kill(); w.wait(); w.stdin.close(); w.stdout.close()
class BridgeFs(unittest.TestCase):
    def test_frame_bounds(self):
        with tempfile.TemporaryDirectory() as t:
            w, _, go, _, answered = driver(build(pathlib.Path(t)), t)
            try:
                for raw in ('', '00', '0000', '000000', '00000000', '01000000', 'ffffffff', '030000007b7d'):
                    with self.subTest(raw=raw):
                        go('raw ' + raw)
                        answered('{"ok":false,"error":"frame"}')
                # A header ending exactly at frame end is parsed, with zero payload.
                go('raw 020000007b7d')
                answered('{"ok":false,"error":"path"}')
            finally:
                close(w)

    def test_read_write_through_loader(self):
        with tempfile.TemporaryDirectory() as t:
            d = pathlib.Path(t); w, do, go, reply, answered = driver(build(d), t)
            try:
                # read of a missing file
                go('read /data/openleonida/config.json 0 100'); answered('{"ok":false,"error":"open"}')
                # read of a directory is not a file
                go('read /data 0 100'); answered('{"ok":false,"error":"open"}')
                # write creates the parent directories
                self.assertFalse((d / 'data').exists())
                go('write /data/openleonida/config.json 0 1 {"god":1,"x":25}'); answered('{"ok":true,"len":16,"total":16}')
                self.assertEqual((d / 'data/openleonida/config.json').read_bytes(), b'{"god":1,"x":25}')
                go('read /data/openleonida/config.json 0 100'); answered('{"ok":true,"len":16,"total":16}', b'{"god":1,"x":25}')
                # read is bounded by max
                go('read /data/openleonida/config.json 0 5'); answered('{"ok":true,"len":5,"total":16}', b'{"god')
                # partial read from an offset (byte 9 of {"god":1,"x":25} is the quote of "x")
                go('read /data/openleonida/config.json 9 6'); answered('{"ok":true,"len":6,"total":16}', b'"x":25')
                go('read /data/openleonida/config.json 7 4'); answered('{"ok":true,"len":4,"total":16}', b'1,"x')
                # offset at the end: empty payload, no garbage
                go('read /data/openleonida/config.json 16 4'); answered('{"ok":true,"len":0,"total":16}')
                go('read /data/openleonida/config.json 17 4'); answered('{"ok":false,"error":"offset"}')
                # in-place overwrite of one byte (the "2" of 25)
                text = '{"god":1,"x":25}'
                go('write /data/openleonida/config.json 13 0 9'); answered('{"ok":true,"len":1,"total":16}')
                self.assertEqual((d / 'data/openleonida/config.json').read_text(), text[:13] + '9' + text[14:])
                # a second write without truncate at offset 0 overwrites in place and keeps the longer trailing content
                go('write /data/openleonida/state.bin 0 1 abcdefgh'); answered('{"ok":true,"len":8,"total":8}')
                go('write /data/openleonida/state.bin 0 0 XY'); answered('{"ok":true,"len":2,"total":8}')
                self.assertEqual((d / 'data/openleonida/state.bin').read_bytes(), b'XYcdefgh')
                go('read /data/openleonida/state.bin 0 100'); answered('{"ok":true,"len":8,"total":8}', b'XYcdefgh')
                # with truncate the file ends with the write
                go('write /data/openleonida/state.bin 0 1 Z'); answered('{"ok":true,"len":1,"total":1}')
                self.assertEqual((d / 'data/openleonida/state.bin').read_bytes(), b'Z')
                # binary payload (NUL and high bytes), appended at the end
                go('writehex /data/openleonida/state.bin 1 0 00ff7f'); answered('{"ok":true,"len":3,"total":4}')
                go('read /data/openleonida/state.bin 0 100'); answered('{"ok":true,"len":4,"total":4}', b'Z\x00\xff\x7f')
                # the loader stepping again before the menu took the reply must not throw the file reply away
                self.assertEqual(do('step'), '0'); answered('{"ok":true,"len":4,"total":4}', b'Z\x00\xff\x7f')
                # a write at an offset into a missing file does not create it
                go('write /data/openleonida/new.bin 3 0 abc'); answered('{"ok":false,"error":"open"}')
                self.assertFalse((d / 'data/openleonida/new.bin').exists())
                # a read larger than the frame is cut to what one frame carries; total still names the file size
                (d / 'data/big.bin').write_bytes(b'\x01' * 40000)
                go('read /data/big.bin 0 100000')
                st, kind, ln, hdr, data = reply()
                self.assertEqual((st, kind), (DONE, FS_RESP)); n = ln - 4 - len(hdr)
                self.assertEqual((hdr, len(data)), ('{"ok":true,"len":%d,"total":40000}' % n, n), 'payload must be exactly len bytes')
                self.assertGreater(n, 16000); self.assertLessEqual(ln, 16384); self.assertEqual(data, b'\x01' * n)
                go('read /data/big.bin 39990 100000'); answered('{"ok":true,"len":10,"total":40000}', b'\x01' * 10)
                # a path with .. cannot leave the root
                go('write /data/../escape 0 1 x'); answered('{"ok":false,"error":"path"}')
                self.assertFalse((d / 'escape').exists()); self.assertFalse((d.parent / 'escape').exists())
                go('read /../%s/escape 0 4' % d.name); answered('{"ok":false,"error":"path"}')
                # an MCP text frame for the menu is left alone: step 0, still PENDING, no file-service reply over fs_resp
                self.assertEqual(do('mcp'), '0')
                st, kind, ln, hdr, data = reply()
                self.assertEqual((st, kind), (PENDING, 0), 'MCP frame: kind stays text, state stays PENDING')   # 0 = OL_RPC_MCP
                self.assertEqual(hdr, '{"ok":false,"error":"path"}')
            finally:
                close(w)

    def test_list_directory(self):
        """{"op":"list","path":...}: the entry names of a directory, files only, NUL-terminated each, sorted by strcmp"""
        with tempfile.TemporaryDirectory() as t:
            d = pathlib.Path(t); w, do, go, reply, answered = driver(build(d), t)
            try:
                tp = d / 'data/leonida/xml/teleports'
                tp.mkdir(parents=True)
                (tp / 'b.xml').write_text('b'); (tp / 'a.xml').write_text('a'); (tp / 'c.xml').write_text('c')
                (tp / 'ab').mkdir()                      # would sort between a.xml and b.xml if it were listed
                names = b'a.xml\0b.xml\0c.xml\0'
                go('list /data/leonida/xml/teleports')
                answered('{"ok":true,"len":%d,"total":%d}' % (len(names), len(names)), names)
                # an empty directory is an empty payload, not an error
                (d / 'data/leonida/xml/empty').mkdir()
                go('list /data/leonida/xml/empty'); answered('{"ok":true,"len":0,"total":0}')
                # strcmp order: uppercase before lowercase
                (d / 'data/leonida/xml/case').mkdir(); (d / 'data/leonida/xml/case/a.xml').write_text(''); (d / 'data/leonida/xml/case/B.xml').write_text('')
                case = b'B.xml\0a.xml\0'
                go('list /data/leonida/xml/case'); answered('{"ok":true,"len":%d,"total":%d}' % (len(case), len(case)), case)
                # a missing directory, and a file that is not a directory
                go('list /data/leonida/xml/missing'); answered('{"ok":false,"error":"open"}')
                go('list /data/leonida/xml/teleports/a.xml'); answered('{"ok":false,"error":"open"}')
                # a path with .. cannot leave the root
                go('list /../%s' % d.name); answered('{"ok":false,"error":"path"}')
                # too many names for one reply frame: refused, not truncated
                big = d / 'data/leonida/xml/big'; big.mkdir()
                for i in range(100): (big / ('%03d' % i + 'x' * 200)).write_text('')
                go('list /data/leonida/xml/big'); answered('{"ok":false,"error":"frame"}')
                # the other ops are unchanged
                go('read /data/leonida/xml/teleports/a.xml 0 10'); answered('{"ok":true,"len":1,"total":1}', b'a')
            finally:
                close(w)

    def test_whole_filesystem_root(self):
        """bridge_run() on the console sets root "/": absolute paths resolve under the real root, .. still refused"""
        self.assertIn('br.root = "/"', (L / 'source/main.c').read_text(), 'bridge_run must set br.root = "/"')
        with tempfile.TemporaryDirectory() as t:
            d = pathlib.Path(t); w, do, go, reply, answered = driver(build(d), t, '/')
            try:
                rel = '/%s/data/openleonida/settings.json' % d.resolve().relative_to('/')
                go('read %s 0 100' % rel); answered('{"ok":false,"error":"open"}')
                go('write %s 0 1 {"a":1}' % rel); answered('{"ok":true,"len":7,"total":7}')
                self.assertEqual((d / 'data/openleonida/settings.json').read_bytes(), b'{"a":1}')
                go('read %s 0 100' % rel); answered('{"ok":true,"len":7,"total":7}', b'{"a":1}')
                go('write /data/../escape 0 1 x'); answered('{"ok":false,"error":"path"}')
                self.assertFalse((d.parent / 'escape').exists()); self.assertFalse(pathlib.Path('/escape').exists())
            finally:
                close(w)
