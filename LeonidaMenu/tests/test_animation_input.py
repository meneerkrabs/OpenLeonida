import ctypes
import pathlib
import subprocess
import tempfile
import unittest


SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'
MAX_BYTES = 159


class AnimationInput(ctypes.Structure):
    _fields_ = [('dict', ctypes.c_char * (MAX_BYTES + 1)),
                ('clip', ctypes.c_char * (MAX_BYTES + 1))]


class TestAnimationInput(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        library = pathlib.Path(tmp.name) / 'animation_input.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-ffreestanding', '-std=c17',
                        '-Wall', '-Wextra', '-Werror',
                        str(SRC / 'animation_input.c'), '-o', str(library)], check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.ol_animation_input_parse.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                                      ctypes.POINTER(AnimationInput)]
        cls.lib.ol_animation_input_parse.restype = ctypes.c_int

    def assert_pair(self, text, dictionary, clip, *, length=None):
        raw = (ctypes.c_char * len(text)).from_buffer_copy(text)
        out = AnimationInput()
        ctypes.memset(ctypes.byref(out), 0xA5, ctypes.sizeof(out))
        result = self.lib.ol_animation_input_parse(
            ctypes.cast(raw, ctypes.c_char_p), len(text) if length is None else length,
            ctypes.byref(out))
        self.assertEqual(result, 1)
        self.assertEqual(out.dict, dictionary)
        self.assertEqual(out.clip, clip)

    def assert_rejected(self, text, *, length=None):
        out = AnimationInput()
        ctypes.memset(ctypes.byref(out), 0xA5, ctypes.sizeof(out))
        before = bytes(out)
        self.assertEqual(self.lib.ol_animation_input_parse(
            text, len(text) if length is None else length, ctypes.byref(out)), 0)
        self.assertEqual(bytes(out), before)

    def test_splits_space_delimited_pair_without_changing_case(self):
        self.assert_pair(b'Amb@Idle_2 Idle_01', b'Amb@Idle_2', b'Idle_01')

    def test_accepts_a_run_of_ascii_spaces_between_names(self):
        self.assert_pair(b'dict   clip', b'dict', b'clip')

    def test_reads_only_the_requested_span(self):
        self.assert_pair(b'dict clip extra', b'dict', b'clip', length=len(b'dict clip'))

    def test_accepts_maximum_length_without_truncating_either_name(self):
        name = b'a' * (MAX_BYTES - 2)
        self.assert_pair(name + b' b', name, b'b')
        self.assert_pair(b'b ' + name, b'b', name)

    def test_rejects_overlength_span_without_truncating(self):
        self.assert_rejected(b'a ' + b'b' * (MAX_BYTES - 1))

    def test_rejects_missing_names(self):
        for text in (b'', b' ', b'dict', b'dict ', b'dict   ', b' clip'):
            with self.subTest(text=text):
                self.assert_rejected(text)

    def test_rejects_trailing_space_or_extra_tokens(self):
        for text in (b'dict clip ', b'dict clip extra'):
            with self.subTest(text=text):
                self.assert_rejected(text)

    def test_rejects_bytes_outside_the_local_grammar(self):
        for text in (b'dict\tclip', b'dict clip\n', b'dict,clip', b'dict "clip"',
                     b'dict cl\xc3\xadp', b'di\x00ct clip', b'dict clip\x00'):
            with self.subTest(text=text):
                self.assert_rejected(text)

    def test_rejects_null_pointers(self):
        self.assert_rejected(None, length=5)
        self.assertEqual(self.lib.ol_animation_input_parse(b'd c', 3, None), 0)


if __name__ == '__main__':
    unittest.main()
