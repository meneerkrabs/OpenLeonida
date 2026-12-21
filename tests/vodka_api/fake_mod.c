/* Separately compiled mod object. No dependency on the host driver or menu. */
#include "vicehook.h"
#include <assert.h>

static HMODULE owner;

static void script(void)
{
    unsigned frame = 0;
    for (;;) {
        nativeInit(UINT64_C(0x6471F11FF69D8A77)); /* PLAYER_PED_ID */
        uint64_t *ped = nativeCall();
        assert(ped && ped[0] == 11 && ped[1] == 22);
        uint64_t value = ped[1] + ++frame;
        assert(memWrite(owner, &value, sizeof value));
        logLine("updated");
        scriptWait(frame == 1 ? 0 : 25);
    }
}

/* The host uses the module's own scratch word as its identity. */
BOOL DllMain(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        owner = module;
        scriptRegister(module, script);
        logLine("attached");
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
        logLine("detached");
    }
    return TRUE;
}
