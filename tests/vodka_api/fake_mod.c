/* Separately compiled mod object. No dependency on the host driver or menu. */
#include "vicehook.h"
#include "storage.h"
#include <assert.h>
#include <string.h>

static HMODULE owner;

static void files(void)
{
    const char *bad[] = {NULL, "", ".", "../state", "a/b", "/etc", "C:\\bad", ".vw-stage",
                         "link", "hard", "pipe", "folder", "a\nb", "state..txt",
                         "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijkl"};
    char buf[128];
    size_t n;
    assert(vw_ini_get("pandamart.ini", "unsold_vehicle", buf, sizeof buf));
    assert(!strcmp(buf, "5400")); /* can read the entire v7 price file */
    static char full[VW_FILE_LIMIT];
    memset(full, 'x', sizeof full);
    assert(vw_file_write("full.ini", full, sizeof full));
    assert(!vw_ini_set("full.ini", "k", "0"));
    assert(vw_file_read("full.ini", full, sizeof full, &n) && n == sizeof full);
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        assert(!vw_file_read(bad[i], buf, sizeof buf, &n));
        assert(!vw_file_write(bad[i], "x", 1));
    }
    assert(vw_file_write("state-1.txt", "a\0b", 3));
    assert(!vw_file_write("state-1.txt", "x", SIZE_MAX));
    assert(!vw_file_read("state-1.txt", buf, 2, &n) && n == 0);
    assert(vw_file_read("state-1.txt", buf, 3, &n) && n == 3 && !memcmp(buf, "a\0b", n));
    assert(!vw_ini_get("state-1.txt", "key", buf, sizeof buf));
    assert(!vw_ini_set("state-1.txt", "key", "value"));
    assert(vw_ini_set("phonemod.ini", "LARP_SHOP", "0"));
    assert(vw_ini_set("phonemod.ini", "PHONEMOD_LANG", "nl"));
    assert(vw_ini_set("phonemod.ini", "LARP_SHOP", "1"));
    assert(vw_ini_get("phonemod.ini", "PHONEMOD_LANG", buf, 3) && !strcmp(buf, "nl"));
    assert(!vw_ini_get("phonemod.ini", "LARP_SHOP", buf, 1));
    assert(!vw_ini_get("phonemod.ini", "missing", buf, sizeof buf));
    assert(!vw_ini_set("../state", "x", "x"));
    assert(!vw_ini_set("phonemod.ini", "key=other", "0"));
    assert(!vw_ini_set("phonemod.ini", "LARP_SHOP", "0\nx=1"));
    assert(!vw_ini_set("phonemod.ini", "LARP_SHOP", "0#comment"));
    const char ini[] = "\xef\xbb\xbf[vehicles]\r\n; ignore\nunsold_vehicle=1\n UNSOLD_VEHICLE = 32 # old";
    assert(vw_file_write("pandamart.ini", ini, sizeof ini - 1));
    assert(vw_ini_get("pandamart.ini", "unsold_vehicle", buf, sizeof buf) && !strcmp(buf, "32"));
    assert(vw_ini_set("pandamart.ini", "unsold_vehicle", "0"));
    assert(vw_ini_get("pandamart.ini", "unsold_vehicle", buf, sizeof buf) && !strcmp(buf, "0"));
    assert(vw_file_read("pandamart.ini", buf, sizeof buf - 1, &n));
    buf[n] = 0;
    assert(strstr(buf, "[vehicles]") && strstr(buf, "0 # old"));
}

BOOL storage_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, files);
    return TRUE;
}


static void hook_tokens(void)
{
    size_t bytes = 0;
    unsigned char *data = getGameImage(&bytes);
    assert(bytes == 8 && data == owner && data == getGameBase());
    unsigned char pattern[] = {7, 8, 9};
    assert(memWrite(data, pattern, sizeof pattern));
    assert(memRead(data, data + 1, 3)); /* overlap */
    assert(!memcmp(data + 1, pattern, 3));
    assert(!memWrite(data + 7, pattern, 2));
    assert(!memWrite(data + 7, pattern, 0));
    assert(!memRead((void *)UINTPTR_MAX, pattern, 1));
    assert(!memRead(data, pattern, SIZE_MAX));
    assert(memWrite(data + 7, pattern, 1));
    void *original = NULL;
    assert(!hookInstall(NULL, data, data + 6, &original, NULL, 0));
    assert(!hookInstall(owner, data, pattern, &original, NULL, 0));
    assert(!hookInstall(owner, data + 7, data, &original, pattern, 3));
    assert(!hookInstall(owner, data, data + 6, &original, pattern, 3));
    assert(!hookInstall(owner, data, data + 6, &original, NULL, 1));
    assert(!hookInstall(owner, data, data + 6, &original, pattern, 65));
    assert(!original);
    int id = hookInstall(owner, data + 1, data + 6, &original, pattern, 3);
    assert(id > 0 && original == data + 1);
    assert(!hookInstall(owner, data + 1, data, &original, NULL, 0));
    WAIT(0);
    assert(hookRemove(id) && !hookRemove(id));
    assert(!memcmp(data + 1, pattern, 3)); /* never writes the target */
    WAIT(0);
    int next = hookInstall(owner, data + 1, data, &original, NULL, 0);
    assert(next > 0 && !hookRemove(id)); /* leave one for detach */
}

BOOL hook_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        owner = module;
        scriptRegister(module, hook_tokens);
    }
    return TRUE;
}

static void phone(void)
{
    VhPad pad;
    assert(!getPadKind() && !getPadState(&pad) && !pad.buttons);
    assert(!phoneAppAdd(0, 7) && phoneAppShown(42) == -1);
    for (unsigned id = 1; id <= 14; ++id) assert(phoneAppAdd(id, id));
    assert(!phoneAppAdd(15, 7) && phoneAppAdd(1, 8));
    assert(!phoneFocusedApp() && !phoneAppShown(1));
    WAIT(0);
    assert(phoneFocusedApp() == 1 && phoneAppShown(1) == 1);
    assert(getPadKind() == VH_PAD_PLAYSTATION && getPadState(&pad) && pad.buttons == 3);
    assert(phoneAppRemove(1) && !phoneAppRemove(1) && !phoneFocusedApp());
    assert(phoneAppAdd(15, 42) && !phoneAppShown(15)); /* next open only */
    WAIT(0);
    assert(!phoneFocusedApp() && !phoneAppShown(15) && phoneAppShown(2) == 1);
    assert(!getPadState(&pad) && !pad.buttons && getPadKind() == VH_PAD_PLAYSTATION);
    WAIT(0);
    assert(phoneFocusedApp() == 15 && phoneAppShown(15) == 1 && phoneAppShown(2) == 2);
}

BOOL phone_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, phone);
    return TRUE;
}

static void bump(unsigned index)
{
    unsigned n;
    unsigned *word = (unsigned *)owner + index;
    assert(memRead(word, &n, sizeof n));
    ++n;
    assert(memWrite(word, &n, sizeof n));
}

static void primary(void)
{
    assert(getNativeCount() == 1);
    assert(nativeExists(UINT64_C(0x6471F11FF69D8A77)));
    assert(!nativeExists(UINT64_C(0x6C660BB25792A0F9))); /* valid but not bound */
    nativeInit(UINT64_C(0x6471F11FF69D8A77));
    for (unsigned i = 0; i < 17; ++i) nativePush64(i);
    assert(!nativeCall());
    bump(0);
    nativeInit(UINT64_C(0x6471F11FF69D8A77));
    uint64_t *cells = nativeCall();
    assert(cells && !cells[15]);
    cells[15] = 123;
    nativeInit(UINT64_C(0x6471F11FF69D8A77));
    WAIT(5);
    assert(cells[15] == 123); /* sibling used different staging and result storage */
    assert(!nativeCall());
    bump(0);
    scriptUnregister(owner);
    WAIT(0);
    assert(0 && "unregistered script resumed");
}

static void secondary(void)
{
    for (unsigned i = 0;; ++i) {
        unsigned *words = owner;
        assert(words[0] == 1 && words[1] == i);
        nativeInit(UINT64_C(0x6471F11FF69D8A77));
        uint64_t *ped = nativeCall();
        assert(ped && ped[1] == 22);
        bump(1);
        WAIT(0);
    }
}

BOOL pair_entry(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        owner = module;
        scriptRegister(module, NULL);
        scriptRegister(module, primary);
        scriptRegisterAdditionalThread(module, secondary);
    }
    return TRUE;
}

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
