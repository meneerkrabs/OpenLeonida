"""Host-only ped requests, using the existing vehicle driver's fake memory and recording seams."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class PedJob(unittest.TestCase):
    def test_requests(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'ped'
            subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                            '-D__attribute__(x)=', '-DOL_HOST_PED_JOB=1', '-I', SRC, HERE / 'ped_job_host.c',
                            HERE / 'fx_host_stub.c', SRC / 'bodyguard_veh.c', SRC / 'bodyguard_more.c',
                            SRC / 'tables/decoded.c', SRC / 'tables/weapon_list.c', SRC / 'spooner_more.c',
                            SRC / 'bodyguard_effects.c', SRC / 'bodyguard_attack2.c', SRC / 'tables/menu_bodyguard.c',
                            SRC / 'spooner_effects.c', SRC / 'spooner_menu.c', SRC / 'tables/menu_spooner.c',
                            '-lm', '-o', exe], check=True)
            subprocess.run([exe], check=True)

    def test_capability_is_host_only(self):
        for flags in ([], ['-ffreestanding', '-DOL_HOST_PED_JOB=1']):
            subprocess.run(['cc', '-std=c17', *flags, '-I', SRC, '-fsyntax-only', '-x', 'c', '-'],
                           input='#include "spooner_more.h"\n_Static_assert(!SPOONER_MORE_PED_CAPABLE, "blocked");',
                           text=True, check=True)

    def test_tail_contract(self):
        # Compile the real wrappers without linking any game entry points.
        fx = (SRC / 'fx.c').read_text()
        code = '#include "fx.h"\n#include <assert.h>\n'
        code += fx[fx.index('typedef struct { _Alignas(32)'):fx.index('typedef uint64_t (*FxRaw6)')]
        code += fx[fx.index('FxPair fx_call_pair('):fx.index('uint64_t fx_read64(')]
        code += """
_Static_assert(sizeof(FxStack64) == FX_PED_TAIL_BYTES && FX_PED_TAIL_BYTES == 0x40, "ped tail");
_Static_assert(sizeof(FxStack32) == 0x20, "short tail");
static FxPair pair(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e,uint64_t f) {
    return (FxPair){a+b, c+d+e+f};
}
static uint64_t check(uint64_t a,uint64_t b,uint64_t c,uint64_t d,FxStack64 tail) {
    assert(a == 11 && b == 0 && c == 33 && d == 0);
#if defined(__x86_64__)
    /* With a frame pointer: saved rbp, return address, first stack argument. */
    assert((uintptr_t)&tail == (uintptr_t)__builtin_frame_address(0) + 16);
#endif
    for (unsigned i=0; i<sizeof tail; ++i) assert(!((unsigned char*)&tail)[i]);
    return 17;
}
int main(void) {
    volatile uint64_t guard = 0xdeadbeef;
    uint64_t a[] = {11,0,33};
    FxPair p = fx_call_pair((uintptr_t)pair,a,3);
    assert(p.rax == 11 && p.rdx == 33);
    assert(fx_call_tail60((uintptr_t)check,a,3) == 17);
    assert(guard == 0xdeadbeef);
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'abi'
            arch = []
            if sys.platform == 'darwin' and Path('/Library/Apple/usr/libexec/oah/runtime').exists():
                arch = ['-arch', 'x86_64']
            subprocess.run(['cc', *arch, '-std=c17', '-fno-omit-frame-pointer', '-I', SRC,
                            '-x', 'c', '-', '-o', exe], input=code, text=True, check=True)
            subprocess.run([exe], check=True)
