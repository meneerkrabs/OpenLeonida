"""Drive the host menu and the loader in separate, deterministic turns."""
import asyncio
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
VISE = ROOT / 'tools/romp/vise-luau'
HOST = VISE / 'build/e2e/menu_host'
sys.path.insert(0, str(ROOT / 'mcp'))
from menu_rpc import MenuError, parse_reply
from saved_locations import parse_list


class MenuE2E(unittest.IsolatedAsyncioTestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(['make', '-j4', '-f', ROOT / 'tools/e2e/Makefile', 'host'],
                       cwd=VISE, check=True)

    async def asyncSetUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.response = self.root / 'response'
        self.rid = 0
        self.host = await asyncio.create_subprocess_exec(
            HOST, cwd=self.root, stdin=asyncio.subprocess.PIPE,
            stdout=asyncio.subprocess.PIPE)
        self.addAsyncCleanup(self.stop_host)
        assert self.host.stdin is not None and self.host.stdout is not None
        self.writer, self.reader = self.host.stdin, self.host.stdout

    async def stop_host(self):
        self.writer.close()
        try:
            self.assertEqual(await asyncio.wait_for(self.host.wait(), 5), 0)
        finally:
            if self.host.returncode is None:
                self.host.kill()
                await self.host.wait()

    async def step(self, command, expected):
        self.writer.write((command + '\n').encode())
        await self.writer.drain()
        # The menu-link glue includes diagnostic spin delays during bytecode load.
        line = await asyncio.wait_for(self.reader.readline(), 90)
        self.assertEqual(line.decode().rstrip(), expected, command)

    def submit(self, tool, **args):
        self.rid += 1
        request = dict(jsonrpc='2.0', id=self.rid, method='tools/call',
                       params=dict(name=tool, arguments=args))
        self.response.unlink(missing_ok=True)
        (self.root / 'request').write_text(json.dumps(request, allow_nan=False))

    async def receive(self):
        await self.step('bridge', 'rpc pending')
        self.assertFalse(self.response.exists())
        await self.step('tick', 'rpc done')
        self.assertFalse(self.response.exists())
        await self.step('bridge', 'idle')
        reply = parse_reply(self.response.read_text(), self.rid)
        self.assertIsNotNone(reply, f'expected JSON-RPC reply id={self.rid}')
        return reply['result']['content'][0]['text']

    async def call(self, tool, **args):
        self.submit(tool, **args)
        return await self.receive()

    async def test_native_round_trip(self):
        # Synthetic identifier, never a game address. Observe what reached the stub.
        text = await self.call('native_call', handler='0x42', args=['7', 'f:1.5', '0x2a'])
        self.assertEqual(text, 'handler=0x00000042 lanes=1111111111111111,2222222222222222,'
                              '3333333333333333,4444444444444444')
        await self.step('native', 'calls=1 handler=42 slots=3 7 3fc00000 2a')
        words = [2**64 - i - 1 for i in range(16)]
        observed = ''
        for calls, n in enumerate((16, 8), start=2):
            args = [hex(x) for x in words[:n]]
            self.assertEqual(await self.call('native_call', handler='0x42', args=args), text)
            observed = f'calls={calls} handler=42 slots={n} ' + ' '.join(f'{x:x}' for x in words[:n])
            await self.step('native', observed)
        with self.assertRaisesRegex(MenuError, 'at most 16 slots'):
            await self.call('native_call', handler='0x42', args=['7'] * 17)
        await self.step('native', observed)

    async def test_saved_teleport_via_file_service(self):
        await self.call('menu_state', open=1, page=47)
        location = dict(name='Pier', x=12.25, y=-47.5, z=3.75)
        xml = self.root / 'data/leonida/xml/teleports/Pier.xml'
        self.assertEqual(await self.call('save_location', **location), 'queued id=1')
        with self.assertRaisesRegex(MenuError, 'save_location busy'):
            await self.call('save_location', **location)
        await self.step('tick', 'fs pending')  # post write
        await self.step('tick', 'fs pending')  # the menu cannot service its own write
        self.assertFalse(xml.exists())
        await self.step('bridge', 'fs done')
        size = xml.stat().st_size
        tree = ET.parse(xml)
        node = tree.find('Location')
        self.assertIsNotNone(node)
        self.assertEqual(node.get('name'), 'Pier')
        self.assertEqual([node.get(k) for k in 'xyz'], ['12.25', '-47.50', '3.75'])
        # Distinguish the actual folder reload from an echo of the save arguments.
        node.set('z', '18.50')
        tree.write(xml)
        await self.step('tick', 'idle')  # write callback, reload scheduled
        await self.step('tick', 'fs pending')  # list
        await self.step('bridge', 'fs done')
        await self.step('tick', 'fs pending')  # list callback posts read
        await self.step('bridge', 'fs done')
        await self.step('tick', 'idle')
        listing = parse_list(await self.call('saved_locations'))
        self.assertEqual(listing['last_save'], f'ok id=1 bytes={size}')
        self.assertEqual(listing['locations'], [dict(location, z=18.5)])
        point = listing['locations'][0]
        await self.step('teleport', 'calls=0 xyz=0,0,0')
        reply = await self.call('teleport', **{k: point[k] for k in 'xyz'})
        self.assertIn('teleport queued', reply)
        await self.step('teleport', 'calls=1 xyz=12.25,-47.5,18.5')

    async def test_script_file_to_three_ticks(self):
        scripts = self.root / 'data/leonida/scripts'
        scripts.mkdir(parents=True)
        shutil.copy(VISE / 'tests/scripts/example.luauc', scripts)
        (scripts / 'ignored.txt').write_text('not bytecode')
        await self.step('tick', 'idle')  # no GO signal, no VM
        await self.step('script', 'not started')
        await self.step('go', 'idle')
        await self.step('tick', 'fs pending')  # VISE posts directory list
        await self.step('bridge', 'fs done')
        await self.step('tick', 'fs pending')  # callback posts bytecode read
        await self.step('script', 'not loaded')
        # An RPC arrives while the script read owns the only mailbox.
        self.submit('menu_state', open=1)
        await self.step('bridge', 'fs done')
        await self.step('bridge', 'fs done')  # still waiting for the menu
        self.assertFalse(self.response.exists())
        await self.step('script', 'not loaded')
        await self.step('tick', 'idle')
        await self.step('script', 'enabled=1 errors=0 code=37 ticks=1')
        log = self.root / 'leonida_loader.log'
        self.assertTrue(log.exists(), 'no output from the production VISE host log')
        self.assertEqual(log.read_text(), 'vise log 1 deck-plugin loaded\n')
        self.assertEqual(await self.receive(), 'open=1 page=0 sel=0 depth=0')
        await self.step('script', 'enabled=1 errors=0 code=37 ticks=2')
        self.assertEqual(log.read_text().splitlines()[1:], ['vise log 2 1', 'vise log 3 2'])
        await self.call('menu_state', open=0)
        await self.step('script', 'enabled=1 errors=0 code=37 ticks=3')
        await self.step('bridge', 'idle')  # polling twice must not replay old lines
        self.assertEqual(log.read_text().splitlines(), ['vise log 1 deck-plugin loaded',
                                                       'vise log 2 1', 'vise log 3 2', 'vise log 4 3'])

    async def test_open_switch_and_close(self):
        await self.step('ready', '0')
        nonce = '1234567890abcdef' * 2
        self.assertEqual(await self.call('menu_status', nonce=nonce),
                         f'menu_ready=true nonce={nonce} session={nonce} tick=1')
        await self.step('ready', '1')
        self.assertEqual(await self.call('menu_state'), 'open=0 page=0 sel=0 depth=0')
        self.assertEqual(await self.call('menu_state', open=1), 'open=1 page=0 sel=0 depth=0')
        for page in (11, 47):  # Teleport -> Saved locations
            self.assertEqual(await self.call('menu_state', page=page),
                             f'open=1 page={page} sel=0 depth=0')
        with self.assertRaisesRegex(MenuError, 'page out of range'):
            await self.call('menu_state', page=1001)
        self.assertEqual(await self.call('menu_state'), 'open=1 page=47 sel=0 depth=0')
        await self.call('menu_state', open=0)
        self.assertEqual(await self.call('menu_state'), 'open=0 page=47 sel=0 depth=0')


if __name__ == '__main__':
    unittest.main(verbosity=2)
