import json, os, pathlib, subprocess, tempfile, unittest
M = pathlib.Path(__file__).resolve().parents[1]; L = M.parent / 'LeonidaLoader'
PING = '{"jsonrpc":"2.0","id":1,"method":"ping"}'

class FsClient(unittest.TestCase):
    def setUp(self):
        self.assertTrue((M / 'src/fs_client.c').exists(), 'no menu-side file client')
        self.t = tempfile.TemporaryDirectory(); self.addCleanup(self.t.cleanup)
        d = pathlib.Path(self.t.name); exe = d / 'worker'
        subprocess.run(['cc', '-std=c17', '-Wall', '-Werror', '-Wno-unused-function', '-DOL_TICK_RPC', '-I' + str(M / 'src'), '-I' + str(L / 'source'),
                        str(M / 'tests/fs_client_worker.c'), str(M / 'tests/mcp_host_stub.c'), str(L / 'source/bridge.c'),
                        *[str(M / 'src' / f) for f in ('savedloc.c', 'osk.c', 'mcp_savedloc.c', 'fs_client.c', 'menu_lifecycle.c', 'mcp_protocol.c', 'tick_rpc.c',
                                                       'community_presets_menu.c', 'community_garage.c', 'community_outfit.c')],
                        '-o', str(exe)], check=True)
        self.w = subprocess.Popen([str(exe), self.t.name], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.stop)
        self.d = d

    def stop(self):
        if self.w.poll() is None: self.w.kill()
        self.w.wait(); self.w.stdin.close(); self.w.stdout.close()

    def do(self, c):
        self.w.stdin.write(c + '\n'); self.w.stdin.flush()
        r = self.w.stdout.readline().rstrip('\n'); self.assertTrue(r, 'worker stopped'); return r

    def exchange(self, cmd):
        """post, prove nothing arrives without the loader, let the loader serve, deliver on the next menu tick"""
        self.assertEqual(self.do(cmd), 'posted 1')
        self.assertEqual(self.do('tick'), 'tick delivered 0 busy 1')
        self.assertEqual(self.do('tick'), 'tick delivered 0 busy 1')
        self.assertEqual(self.do('step'), 'step 0')
        self.assertEqual(self.do('busy'), 'busy 1')           # the reply waits in the box for the menu tick
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        return self.do('result')

    def rpc(self, tool, **args):
        line = self.do('mcp ' + json.dumps(dict(jsonrpc='2.0', id=2, method='tools/call',
                                                params=dict(name=tool, arguments=args))))
        self.assertTrue(line.startswith('mcp 1 '), line)
        res = json.loads(line[6:])['result']
        return res.get('isError', False), res['content'][0]['text']

    def test_save_queued_then_busy_then_written(self):
        path = self.d / 'data/leonida/xml/teleports/Pier.xml'
        err, text = self.rpc('save_location', name='Pier', x=1.25, y=-2.5, z=3)
        self.assertFalse(err, text)
        self.assertEqual(text, 'queued id=1')
        self.assertEqual(self.do('box'), 'box 0 0')
        err, text = self.rpc('save_location', name='Other', x=4, y=5, z=6)
        self.assertTrue(err)
        self.assertIn('busy', text)
        self.assertFalse(path.exists())
        self.assertEqual(self.do('tick'), 'tick delivered 0 busy 1')
        self.assertEqual(json.loads(self.do('header'))['path'], '/data/leonida/xml/teleports/Pier.xml')
        for op in ('write', 'list', 'read'):
            self.assertEqual(json.loads(self.do('header'))['op'], op)
            self.assertEqual(self.do('step'), 'step 0')
            self.do('tick')
            self.do('tick')
        self.assertIn('name="Pier"', path.read_text())
        self.assertFalse(path.with_name('Other.xml').exists())
        err, text = self.rpc('saved_locations')
        self.assertFalse(err)
        self.assertIn(f'last_save=ok id=1 bytes={path.stat().st_size}\n', text)
        self.assertIn('Pier|1.25|-2.50|3.00', text)
        self.assertEqual(self.rpc('saved_locations', reload=True), (False, 'listing'))
        self.assertEqual(self.do('tick'), 'tick delivered 0 busy 1')

    def test_save_write_error(self):
        (self.d / 'data').write_text('blocks directory creation')
        self.assertFalse(self.rpc('save_location', name='Pier', x=1, y=2, z=3)[0])
        for _ in range(3):
            self.do('tick')
            self.do('step')
        self.do('tick')
        self.assertIn('last_save=error id=1', self.rpc('saved_locations')[1])
        self.assertEqual(self.rpc('save_location', name='Retry', x=4, y=5, z=6), (False, 'queued id=2'))

    def test_fs_header_json(self):
        self.assertEqual(self.do('post write /test 0 1 hello'), 'posted 1')
        self.assertEqual(json.loads(self.do('header'))['offset'], 0)

    def test_write_then_read(self):
        self.assertEqual(self.do('mcp ' + PING), 'mcp 1 {"jsonrpc":"2.0","id":1,"result":{}}')  # text frame answered
        self.assertEqual(self.exchange('post write /data/cfg.txt 0 1 hello world'),
                         'result ok 1 len 11 total 11 error - tag 1 data -')
        self.assertEqual((self.d / 'data/cfg.txt').read_text(), 'hello world')
        self.assertEqual(self.do('calls'), 'calls 1')
        self.assertEqual(self.do('tick'), 'tick delivered 0 busy 0')      # delivered exactly once
        self.assertEqual(self.do('calls'), 'calls 1')
        self.assertEqual(self.exchange('post read /data/cfg.txt 0 100'), 'result ok 1 len 11 total 11 error - tag 2 data ' + b'hello world'.hex())
        self.assertEqual(self.exchange('post read /data/cfg.txt 6 5'), 'result ok 1 len 5 total 11 error - tag 3 data ' + b'world'.hex())
        self.assertEqual(self.exchange('post read /data/cfg.txt 11 5'), 'result ok 1 len 0 total 11 error - tag 4 data -')   # at EOF
        self.assertEqual(self.exchange('post write /data/cfg.txt 6 0 WORLD'), 'result ok 1 len 5 total 11 error - tag 5 data -')  # in place
        self.assertEqual((self.d / 'data/cfg.txt').read_text(), 'hello WORLD')
        self.assertEqual(self.exchange('post write /data/cfg.txt 0 1 hi'), 'result ok 1 len 2 total 2 error - tag 6 data -')  # replaced
        self.assertEqual((self.d / 'data/cfg.txt').read_text(), 'hi')
        self.assertEqual(self.exchange('post read /data/cfg.txt 0 4'), 'result ok 1 len 2 total 2 error - tag 7 data ' + b'hi'.hex())
        self.assertEqual(self.do('mcp ' + PING), 'mcp 1 {"jsonrpc":"2.0","id":1,"result":{}}')

    def test_list(self):
        """ol_fs_list end to end: the loader serves {"op":"list"} and the client delivers the names like a read's bytes"""
        tp = self.d / 'data/xml/teleports'; tp.mkdir(parents=True)
        (tp / 'b.xml').write_text('b'); (tp / 'a.xml').write_text('a'); (tp / 'c.xml').write_text('c'); (tp / 'sub').mkdir()
        names = b'a.xml\0b.xml\0c.xml\0'
        self.assertEqual(self.exchange('post list /data/xml/teleports'),
                         'result ok 1 len %d total %d error - tag 1 data %s' % (len(names), len(names), names.hex()))
        self.assertEqual(self.do('calls'), 'calls 1')
        # refused while busy: a second list, a read and a write are not sent, the first one still completes
        self.assertEqual(self.do('post list /data/xml/teleports'), 'posted 1')
        self.assertEqual(self.do('post list /data/xml/teleports'), 'posted 0')
        self.assertEqual(self.do('post read /data/xml/teleports/a.xml 0 4'), 'posted 0')
        self.assertEqual(self.do('post write /data/xml/teleports/a.xml 0 1 x'), 'posted 0')
        self.assertEqual(self.do('calls'), 'calls 1')
        self.assertEqual(self.do('step'), 'step 0')
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        self.assertEqual(self.do('result'), 'result ok 1 len %d total %d error - tag 2 data %s' % (len(names), len(names), names.hex()))
        # an empty directory: ok with no bytes (tags 3-5 went to the three refused posts above)
        (self.d / 'data/xml/empty').mkdir()
        self.assertEqual(self.exchange('post list /data/xml/empty'), 'result ok 1 len 0 total 0 error - tag 6 data -')
        # a missing directory
        self.assertEqual(self.exchange('post list /data/xml/missing'), 'result ok 0 len 0 total 0 error open tag 7 data -')
        # an unsafe absolute path is sent and refused by the loader, not the client
        self.assertEqual(self.do('post list /../x'), 'posted 1'); self.do('step')
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        self.assertEqual(self.do('result').split(' error ')[1].split(' ')[0], 'path')
        self.assertEqual(self.do('post list xml'), 'posted 0')
        self.assertEqual(self.do('post list /data/caf\xe9'), 'posted 0')
        # a read and a write through the same box still work
        self.assertEqual(self.exchange('post read /data/xml/teleports/b.xml 0 10'), 'result ok 1 len 1 total 1 error - tag 11 data 62')
        self.assertEqual(self.exchange('post write /data/xml/teleports/a.xml 0 1 Z'), 'result ok 1 len 1 total 1 error - tag 12 data -')
        self.assertEqual((tp / 'a.xml').read_text(), 'Z')
        self.assertEqual(self.do('mcp ' + PING), 'mcp 1 {"jsonrpc":"2.0","id":1,"result":{}}')
        self.assertEqual(self.do('box'), 'box 0 0')

    def test_garage_browser_reads_preset_through_real_file_service(self):
        garage = self.d / 'data/leonida/xml/garage'
        garage.mkdir(parents=True)
        captured = os.environ.get('OPENLEONIDA_GARAGE_FIXTURE')
        if captured:
            data = pathlib.Path(captured).read_bytes()
            expected = ('Recovered garage slot 1', '0x813b4b530e463889', '104', 'Off')
        else:
            data = (b"<?xml version='1.0' encoding='utf-8'?>\n"
                    b'<Vehicle version="1" name="Bridge test" model="0x0123456789ABCDEF" neon="2">'
                    b'<Part hash="0x12345678" /><Part hash="0xFEECF001" /></Vehicle>')
            expected = ('Bridge test', '0x0123456789abcdef', '2', 'Green')
        preset = garage / 'test-preset.xml'
        preset.write_bytes(data)
        self.assertEqual(self.do('garage open'), 'Status=1 file')
        self.assertEqual(self.do('garage row 2'), 'test-preset.xml')
        self.assertEqual(self.do('garage select 2'), 'Status=Read OK (view only)')
        for row, label, value in zip((2, 4, 5, 6), ('Name', 'Model hash', 'Part records', 'Neon'), expected):
            self.assertEqual(self.do(f'garage row {row}'), f'{label}={value}')
        self.assertEqual(preset.read_bytes(), data)
        self.assertEqual(list(garage.iterdir()), [preset])

    def test_busy_refuses_second(self):
        self.assertEqual(self.do('post read /data/cfg.txt 0 4'), 'posted 1')
        self.assertEqual(self.do('post read /data/cfg.txt 0 4'), 'posted 0')          # one outstanding request
        self.assertEqual(self.do('post write /data/cfg.txt 0 1 x'), 'posted 0')
        self.assertEqual(self.do('mcp ' + PING), 'mcp 0 -')                              # the box holds the file frame
        self.assertEqual(self.do('calls'), 'calls 0')
        self.assertEqual(self.do('step'), 'step 0')
        self.assertEqual(self.do('mcp ' + PING), 'mcp 0 -')                              # still held until the menu takes the reply
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        self.assertEqual(self.do('result'), 'result ok 0 len 0 total 0 error open tag 1 data -')
        self.assertEqual(self.do('post read /data/cfg.txt 0 4'), 'posted 1')           # free again
        self.assertEqual(self.do('step'), 'step 0'); self.do('tick')

    def test_missing_file_and_bad_requests(self):
        self.assertEqual(self.exchange('post read /data/missing.txt 0 10'), 'result ok 0 len 0 total 0 error open tag 1 data -')
        self.assertEqual(self.do('calls'), 'calls 1')
        self.assertFalse((self.d / 'data/missing.txt').exists())
        self.assertEqual(self.do('busy'), 'busy 0')
        self.assertEqual(self.do('post read cfg.txt 0 4'), 'posted 0')
        self.assertEqual(self.do('post write cfg.txt 0 1 x'), 'posted 0')
        self.assertEqual(self.do('post read /data/caf\xe9.txt 0 4'), 'posted 0')
        self.assertEqual(self.do('post write /data/caf\xe9.txt 0 1 x'), 'posted 0')
        self.assertEqual(self.do('post bigwrite'), 'posted 0')
        self.assertEqual(self.do('busy'), 'busy 0'); self.assertEqual(self.do('calls'), 'calls 1')
        self.assertEqual(self.do('box'), 'box 0 0')          # nothing was claimed
        self.assertEqual(self.do('mcp ' + PING), 'mcp 1 {"jsonrpc":"2.0","id":1,"result":{}}')
        self.assertEqual(self.do('post read /data/a"b 0 4'), 'posted 1'); self.do('step')  # a quote travels escaped; no such file
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        self.assertEqual(self.do('result').split(' error ')[1].split(' ')[0], 'open')

    def test_menu_ticks_between_the_loaders_kind_and_state_write(self):
        """bridge.c writes kind=FS_RESP before state=DONE. A menu tick in between must neither fail the request nor touch the box."""
        (self.d / 'data').mkdir(); (self.d / 'data/cfg.txt').write_text('hello')
        self.assertEqual(self.do('post read /data/cfg.txt 0 8'), 'posted 1')
        self.assertEqual(self.do('raw 2 2'), 'raw 2 2')          # kind already says reply, state still PENDING
        self.assertEqual(self.do('tick'), 'tick delivered 0 busy 1')
        self.assertEqual(self.do('calls'), 'calls 0')
        self.assertEqual(self.do('box'), 'box 2 2')               # untouched: still the loader's turn
        self.assertEqual(self.do('raw 1 2'), 'raw 1 2')          # back to the request as the loader had it
        self.assertEqual(self.do('step'), 'step 0')
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        self.assertEqual(self.do('result'), 'result ok 1 len 5 total 5 error - tag 1 data 68656c6c6f')

    def test_loader_steps_again_before_the_menu_takes_the_reply(self):
        """A second loader step on a DONE file reply leaves it for the menu (bridge.c): the client gets the real reply."""
        self.assertEqual(self.do('post read /data/cfg.txt 0 4'), 'posted 1')
        self.assertEqual(self.do('step'), 'step 0')
        self.assertEqual(self.do('step'), 'step 0')
        self.assertEqual(self.do('box'), 'box 4 2')
        self.assertEqual(self.do('busy'), 'busy 1')
        self.assertEqual(self.do('tick'), 'tick delivered 1 busy 0')
        self.assertTrue('error open' in self.do('result'), 'the missing-file reply must arrive, not a frame error')
        self.assertEqual(self.do('box'), 'box 0 0')
        self.assertEqual(self.do('mcp ' + PING), 'mcp 1 {"jsonrpc":"2.0","id":1,"result":{}}')
        self.assertEqual(self.do('post write /data/cfg.txt 0 1 ok'), 'posted 1'); self.do('step'); self.do('tick')
        self.assertEqual((self.d / 'data/cfg.txt').read_text(), 'ok')

if __name__ == '__main__':
    unittest.main()
