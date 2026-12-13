"""Back to my character: record exact calls on the script tick, not the action thread."""
import pathlib
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
PROBE = r'''
#include <assert.h>
#include "fx.h"
#include "globals.h"
#include "osk.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"
#include "fun_menu.h"
#include "tables.h"
extern const MenuItem kFunAlien[8];

const ModelRow kModels[1664] = {0};
volatile int32_t g_mdlReq;
int32_t g_mdlIdx, g_frame, g_pmSlot, g_pmRandomEvery, g_selfKeepModel;
ModelState g_mdl;
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; assert(0); return 0; }
uint64_t fx_read64(uintptr_t addr) { (void)addr; assert(0); return 0; }
uint32_t g_sndQueue[4], g_sndDue[4];
char g_pmSlotText[PM_TEXT_CAP];
int ol_osk_open(const char* title, const char* def) { (void)title; (void)def; return 0; }
int ol_osk_poll(char* out, unsigned len) { (void)out; (void)len; return 0; }
extern FxEntity fx_host_player;
extern int fx_host_count, fx_host_rules, fx_host_ok, fx_host_fail;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];

static ModelState model = {.saved_ped_id = {13, 14}, .previous_ped_id = {21, 22}};
static int perform(void) { return playermodel_return(&model); }

int main(int argc, char** argv) {
    assert(argc == 2);
    int test = argv[1][0];
    fx_host_player = (FxEntity){{21, test == 'u' ? 23u : 22u}};
    fx_host_rules = 3;
    fx_host_rule_handler[0] = 0x6eeeb50;
    fx_host_rule_handler[1] = 0x6f5b4f0;
    fx_host_rule_handler[2] = 0x707c7a0;
    fx_host_rule_result[0][1] = test == 'v';
    fx_host_rule_result[1][0] = test != 's';
    fx_host_rule_result[2][0] = test != 'r';
    playermodel_effects_bind_return(perform);
    if (argv[1][1] == '-') {
        const MenuItem* row = &kFunAlien[2];
        assert(row->type == 0 && row->action == 50 && row->arg == 2);
        assert(!playermodel_effects_action(FUN_MENU_NEARBY_PAGE, row->action, row->arg));
        assert(!playermodel_effects_action(FUN_MENU_ALIEN_PAGE, row->action, 1));
        assert(playermodel_effects_action(FUN_MENU_ALIEN_PAGE, row->action, row->arg));
    } else {
        assert(playermodel_effects_action(OL_PM_OPTIONS_PAGE, 50, 2));
    }
    assert(fx_host_count == 0);
    playermodel_effects_tick();
    int count = test == 'u' ? 0 : test == 'v' ? 1 : test == 's' ? 2 : 3;
    assert(fx_host_count == count);
    if (count > 0) {
        assert(fx_host_calls[0].handler == 0x6eeeb50 && fx_host_calls[0].slots == 3);
        assert(fx_host_calls[0].args[0] == 21 && fx_host_calls[0].args[1] == 22 && !fx_host_calls[0].args[2]);
    }
    if (count > 1) {
        assert(fx_host_calls[1].handler == 0x6f5b4f0 && fx_host_calls[1].slots == 2);
        assert(fx_host_calls[1].args[0] == 13 && fx_host_calls[1].args[1] == 14);
    }
    if (count > 2) {
        assert(fx_host_calls[2].handler == 0x707c7a0 && fx_host_calls[2].slots == 6);
        uint64_t want[6] = {0, 13, 14, 0, 0, 0};
        for (int i = 0; i < 6; ++i) assert(fx_host_calls[2].args[i] == want[i]);
    }
    assert(fx_host_ok == (test == 'o') && fx_host_fail == (test != 'o'));
    assert(model.saved_ped_id[0] == (test == 'o' ? 0 : 13));
    assert(model.saved_ped_id[1] == (test == 'o' ? 0 : 14));
    assert(model.previous_ped_id[0] == 21 && model.previous_ped_id[1] == 22);
    playermodel_effects_tick();
    assert(fx_host_count == count);
}
'''


class ModelReturn(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        probe = pathlib.Path(tmp.name) / 'probe.c'
        probe.write_text(PROBE)
        cls.exe = probe.with_suffix('')
        subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        str(SRC / 'playermodel_effects.c'), str(SRC / 'playermodel_return.c'),
                        str(SRC / 'fun_menu.c'), str(SRC / 'tables' / 'menu_fun.c'),
                        '-D__attribute__(x)=', str(HERE / 'fx_host_stub.c'),
                        str(probe), '-o', str(cls.exe)], check=True, timeout=30)

    def test_fun_alien_row(self):
        pad = (SRC / 'pad.c').read_text()
        self.assertRegex(pad, r'if \(g_page == FUN_MENU_ALIEN_PAGE && item->action == 50 && item->arg == 2\) \{\s*'
                              r'if \(!playermodel_effects_action\(g_page, item->action, item->arg\)\)')
        for scenario in ('o-ok', 'u-unowned', 'v-vehicle', 's-stale', 'r-rejected'):
            with self.subTest(scenario=scenario):
                subprocess.run([self.exe, scenario], check=True, timeout=10)

    def test_return_and_refuse_invalid_states(self):
        for scenario in ('ok', 'unowned', 'vehicle', 'stale', 'rejected'):
            with self.subTest(scenario=scenario):
                subprocess.run([self.exe, scenario], check=True, timeout=10)
