"""Exercise the post-link gate on real ELF shared objects, without the PS5 SDK."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

GUARD = Path(__file__).with_name('check_no_ctors.py')


class ConstructorGuard(unittest.TestCase):
    def link(self, source, *flags):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        elf = Path(tmp.name) / 'fixture.elf'
        if sys.platform == 'darwin':
            cc = ['clang', '--target=x86_64-linux-gnu', '-fuse-ld=lld']
        else:
            # GNU ld normally folds .ctors into .init_array.
            cc = ['cc', '-Wl,--unique=.ctors']
        subprocess.run([*cc, '-shared', '-nostdlib', '-fPIC', *flags, '-x', 'c', '-', '-o', elf],
                       input=source, text=True, check=True)
        return elf

    def check(self, *files, expected=0):
        result = subprocess.run([sys.executable, GUARD, *files], capture_output=True, text=True)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, expected, output)
        return output

    def test_zero_slots_are_allowed(self):
        self.check(self.link('void *p[2] __attribute__((section(".ctors"))) = {0};'))

    def test_nonzero_slots(self):
        for section in ('.ctors', '.init_array'):
            with self.subTest(section=section):
                elf = self.link(f'long p[] __attribute__((section("{section}"))) = {{0, 1}};')
                self.assertIn(section, self.check(elf, expected=1))

    def test_relocated_zero_slot(self):
        # A C constructor has no C++ init symbol; RELA stores its pointer outside the array.
        elf = self.link('__attribute__((constructor)) static void start(void) {}')
        output = self.check(self.link('int clean;'), elf, expected=1)
        self.assertIn('.init_array:', output)
        self.assertIn('1 relocated', output)

    def test_local_symbols_without_arrays(self):
        for name in ('_GLOBAL__sub_I_test', '__cxx_global_var_init.1'):
            with self.subTest(name=name):
                elf = self.link(f'static void f(void) __asm__("{name}"); '
                                '__attribute__((used)) static void f(void) {}')
                self.assertIn(name, self.check(elf, self.link('int clean;'), expected=1))

    def test_stripped_or_invalid_input_fails_closed(self):
        self.check(self.link('int clean;', '-s'), expected=1)
        self.check(__file__, expected=1)


if __name__ == '__main__':
    unittest.main()
