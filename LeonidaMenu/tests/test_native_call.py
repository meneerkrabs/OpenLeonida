"""Exercise the real action with a local NativeCtx receiver, not a game address."""
import pathlib
import subprocess
import tempfile
import unittest

SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'


class NativeCall(unittest.TestCase):
    def test_counted_slots(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp) / 'native'
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I'+str(SRC),
                            str(SRC/'native_call.c'), '-x', 'c', '-', '-o', str(exe)], check=True,
                           input=b'''
#include "natives.h"
#include <assert.h>
int ol_action_native(uintptr_t, const uint64_t *, int, uint64_t[4]);
static int calls, expected;
static void receive(NativeCtx *ctx) {
    assert(ctx->arg_count == expected && !ctx->data_count);
    for (int i = 0; i < expected; ++i) assert(ctx->args[i] == UINT64_MAX - i);
    NativeResult *r = ctx->result;
    for (int i = 0; i < 4; ++i) r->slot[i] = UINT64_MAX - i;
    ++calls;
}
int main(void) {
    uint64_t args[16], out[4];
    uintptr_t handler = (uintptr_t)receive;
    for (int i = 0; i < 16; ++i) args[i] = UINT64_MAX - i;
    for (expected = 0; expected <= 16; ++expected) {
        assert(ol_action_native(handler, expected ? args : NULL, expected, out));
        assert(calls == expected + 1);
        for (int i = 0; i < 4; ++i) assert(out[i] == args[i]);
    }
    assert(!ol_action_native(handler, args, 17, out));
    assert(!ol_action_native(handler, args, -1, out));
    assert(!ol_action_native(handler, NULL, 1, out));
    assert(calls == 17);
}
''')
            subprocess.run([exe], check=True)
