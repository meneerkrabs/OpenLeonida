"""Offline integration tests: python3 tools/test_check_loader_blob.py WORK"""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


WORK = Path(sys.argv.pop(1)) if __name__ == '__main__' else None


@unittest.skipUnless(WORK, 'run tools/test_check_loader_blob.py WORK after build.sh')
class Guard(unittest.TestCase):
    def setUp(self):
        assert WORK is not None
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.menu = root / 'LeonidaMenu.elf'
        self.loader = root / 'LeonidaLoader.elf'
        self.header = root / 'build/menu_syms.h'
        self.header.parent.mkdir()
        self.manifest = root / 'manifest.json'
        for target, source in [(self.menu, 'LeonidaMenu/LeonidaMenu.elf'),
                               (self.loader, 'LeonidaLoader/LeonidaLoader.elf'),
                               (self.header, 'LeonidaLoader/build/menu_syms.h')]:
            shutil.copyfile(WORK / source, target)

    def check_pair(self, expected, *args):
        result = subprocess.run([sys.executable, Path(__file__).with_name('check_loader_blob.py'),
                                 '--menu', self.menu, '--loader', self.loader, *args],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)

    def test_truncated_menu(self):
        self.menu.write_bytes(self.menu.read_bytes()[:-1])
        self.check_pair(1)

    def test_decoy(self):
        menu = self.menu.read_bytes()
        loader = self.loader.read_bytes()
        self.loader.write_bytes(loader.replace(menu, b'X' + menu[1:]) + menu)
        self.check_pair(1)

    def test_header(self):
        original = self.header.read_text()
        for bad in [original.replace('ol_rpc_box 0x', 'ol_rpc_box 0x1'),
                    original.replace('ol_vo_box', 'missing'), original * 2]:
            self.header.write_text(bad)
            self.check_pair(1)
        self.header.unlink()
        self.check_pair(2)

    def test_loader_address(self):
        original = self.loader.read_bytes()
        for line in self.header.read_text().splitlines():
            if '_box ' in line:
                value = int(line.split()[-1].rstrip('ul'), 16)
                needle = value.to_bytes(4, 'little')
                before, menu, after = original.partition(self.menu.read_bytes())
                def corrupt(data):
                    return data.replace(needle, bytes(4))
                self.loader.write_bytes(corrupt(before) + menu + corrupt(after))
                self.check_pair(1)

    def test_manifest(self):
        self.check_pair(0, '--write-manifest', self.manifest)
        record = json.loads(self.manifest.read_text())
        for path in (self.menu, self.loader, self.header):
            self.assertEqual(record['sha256'][path.name], hashlib.sha256(path.read_bytes()).hexdigest())
        self.check_pair(0, '--verify-manifest', self.manifest)
        self.loader.write_bytes(self.loader.read_bytes() + b'changed')
        self.check_pair(1, '--verify-manifest', self.manifest)


    def test_deploy_release_gate(self):
        from deploy_menu import verify_release
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / 'LeonidaMenu').mkdir()
            (root / 'LeonidaLoader' / 'build').mkdir(parents=True)
            for source, target in [
                (WORK / 'LeonidaMenu/LeonidaMenu.elf', root / 'LeonidaMenu/LeonidaMenu.elf'),
                (WORK / 'LeonidaLoader/LeonidaLoader.elf', root / 'LeonidaLoader/LeonidaLoader.elf'),
                (WORK / 'LeonidaLoader/build/menu_syms.h', root / 'LeonidaLoader/build/menu_syms.h'),
                (WORK / 'build-manifest.json', root / 'build-manifest.json'),
            ]:
                shutil.copyfile(source, target)
            elf = root / 'LeonidaLoader/LeonidaLoader.elf'
            ok, detail = verify_release(elf, root / 'build-manifest.json')
            self.assertTrue(ok, detail)
            elf.write_bytes(elf.read_bytes() + b'changed')
            ok, detail = verify_release(elf, root / 'build-manifest.json')
            self.assertFalse(ok, detail)


if __name__ == '__main__':
    unittest.main()
