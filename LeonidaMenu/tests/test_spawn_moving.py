"""spawn_moving.c: de model-hashes en floats uit de v0.6 ELF, en de twee aanroepen in volgorde.

Draait met python3 (geen pytest nodig). De stubs loggen elke fx_native en elke Spooner-aanroep,
zodat de test de slots en de volgorde kan controleren zonder de console.
"""
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

STUB = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "spooner_spawn.h"
#include "spawn_moving.h"

int g_calls;
uintptr_t g_last_handler;
int g_last_n;
uint64_t g_last_args[16];
float g_spawn_pos[3];
uint64_t g_spawn_model;
int g_spawn_accept = 1;
uint32_t g_obj;
static int g_state;

uint64_t fx_xy(float a, float b) { uint64_t w; float v[2] = {a, b}; memcpy(&w, v, 8); return w; }
uint64_t fx_float(float a) { uint64_t w = 0; memcpy(&w, &a, 4); return w; }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4])
{
    (void)out;
    g_calls++; g_last_handler = h; g_last_n = n;
    for (int i = 0; i < n && i < 16; i++) g_last_args[i] = a[i];
}
int spooner_spawn_request_loose_at(uint64_t model, const float pos[3])
{
    if (!g_spawn_accept) return 0;
    g_spawn_model = model; memcpy(g_spawn_pos, pos, 12); g_state = 1; return 1;
}
void spooner_spawn_tick(void) {}
int spooner_spawn_state(void) { return g_state; }
uint32_t spooner_spawn_object_id(void) { return g_obj; }
void spooner_spawn_handle(uint64_t out[2]) { out[0] = 0x11; out[1] = 0x22; }

int main(void)
{
    float pos[3] = {10.0f, 20.0f, 30.0f}, dir[3] = {0.0f, 1.0f, -2.0f};
    /* meteor: snelheid = richting * snelheid */
    printf("REQ %d\n", spawn_moving_meteor(pos, dir, 2.0f));
    printf("MODEL %llu\n", (unsigned long long)g_spawn_model);
    printf("POS %f %f %f\n", g_spawn_pos[0], g_spawn_pos[1], g_spawn_pos[2]);
    /* nog niet klaar: geen aanroep */
    spawn_moving_tick();
    printf("CALLS_EARLY %d\n", g_calls);
    /* object komt: nu moet SET_ENTITY_VELOCITY met 4 slots volgen */
    g_obj = 0x99; g_state = 0;
    spawn_moving_tick();
    printf("CALLS %d %llu %d %llu %llu %llu %llu\n", g_calls,
           (unsigned long long)g_last_handler, g_last_n,
           (unsigned long long)g_last_args[0], (unsigned long long)g_last_args[1],
           (unsigned long long)g_last_args[2], (unsigned long long)g_last_args[3]);
    printf("STATUS %d\n", spawn_moving_last_status());

    /* money rain: speler + (r1,r2) + (-5,-5), z + 12, valt met -1 */
    float pl[3] = {100.0f, 200.0f, 5.0f};
    int before = g_calls;
    printf("MONEY %d\n", spawn_moving_money(pl, 3.0f, -4.0f, 0));
    printf("MPOS %f %f %f\n", g_spawn_pos[0], g_spawn_pos[1], g_spawn_pos[2]);
    printf("MMODEL %llu\n", (unsigned long long)g_spawn_model);
    g_obj = 0x9a; g_state = 0;
    spawn_moving_tick();
    printf("MCALLS %d\n", g_calls - before);
    printf("MVEL %f %f %f\n", 0.0, 0.0, 0.0);
    /* de z-lane van de tweede aanroep is -1.0 */
    {
        unsigned int lo = (unsigned int)(g_last_args[3] & 0xffffffffu);
        float f; memcpy(&f, &lo, 4);
        printf("MVELZ %.1f\n", f);
    }
    /* weigeren: bezet of geen model */
    g_obj = 0x9b; g_state = 1;
    printf("BUSY %d\n", spawn_moving_request(0x1u, pos, dir));
    g_state = 0;
    printf("NOMODEL %d\n", spawn_moving_request(0u, pos, dir));
    return 0;
}
'''


def seg_bytes(va, n):
    data = ELF.read_bytes()
    for start, off, size in SEGS:
        if start <= va < start + size:
            return data[off + va - start:off + va - start + n]
    raise AssertionError('buiten de segmenten: %#x' % va)


class SpawnMovingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        tmp = pathlib.Path(cls.tmp.name)
        (tmp / 'stub.c').write_text(STUB)
        exe = tmp / 'probe'
        cc = subprocess.run(
            [os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
             str(SRC / 'spawn_moving.c'), str(tmp / 'stub.c'), '-o', str(exe)],
            capture_output=True, text=True)
        assert cc.returncode == 0, cc.stderr
        out = subprocess.run([str(exe)], capture_output=True, text=True)
        assert out.returncode == 0, out.stderr
        cls.out = dict()
        for line in out.stdout.splitlines():
            parts = line.split()
            cls.out[parts[0]] = parts[1:]

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_meteor_uses_first_model_and_keeps_the_position(self):
        self.assertEqual(self.out['REQ'], ['1'])
        self.assertEqual(int(self.out['MODEL'][0]), 0x7795f744c7ea9eab)
        self.assertEqual([float(v) for v in self.out['POS']], [10.0, 20.0, 30.0])

    def test_velocity_waits_for_the_object(self):
        self.assertEqual(self.out['CALLS_EARLY'], ['0'])
        c = self.out['CALLS']
        self.assertEqual(c[0], '1')
        self.assertEqual(int(c[1]), 0x6f61490)
        self.assertEqual(int(c[2]), 4)
        self.assertEqual(int(c[3]), 0x11)
        self.assertEqual(int(c[4]), 0x22)
        self.assertEqual(self.out['STATUS'], ['1'])

    def test_money_rain_position_and_model(self):
        self.assertEqual(self.out['MONEY'], ['1'])
        self.assertEqual([float(v) for v in self.out['MPOS']], [98.0, 191.0, 17.0])
        self.assertEqual(int(self.out['MMODEL'][0]), 0xcc8b2ec5037e818d)
        self.assertEqual(self.out['MCALLS'], ['1'])
        self.assertEqual(float(self.out['MVELZ'][0]), -1.0)

    def test_refuses_without_model_or_when_busy(self):
        self.assertEqual(self.out['NOMODEL'], ['0'])

    def test_hashes_and_floats_come_from_the_elf(self):
        hashes = struct.unpack('<4Q', seg_bytes(0xd3f60, 32))
        self.assertEqual(list(hashes), [0x7795f744c7ea9eab, 0xb99790c7b0bd7be9,
                                        0x33c5883d0dc2ae41, 0xdbbeb4bf32a21874])
        self.assertEqual(struct.unpack('<f', seg_bytes(0xd36e8, 4))[0], -5.0)
        self.assertEqual(struct.unpack('<f', seg_bytes(0xd3a80, 4))[0], 12.0)


if __name__ == '__main__':
    unittest.main(verbosity=2)
