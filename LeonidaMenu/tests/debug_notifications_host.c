/* Host translation of the existing notification consumer. The Python harness
 * compiles the real switch, replacing its address constants with these stubs. */
#include <assert.h>
#include <stdint.h>
#include <string.h>

static int32_t g_nfReq;
static unsigned ready = 1, called, feedback;
static uintptr_t hud_instance = 0x1234;
static unsigned expected;
static uintptr_t hud_if_ready(void) { return ready ? hud_instance : 0; }
static void hook_sound(uint32_t hash) { assert(hash == 0x45021b6f); ++feedback; }

static void help(uintptr_t hud, const char* text)
{
    assert(hud == hud_instance && expected == 1);
    assert(!strcmp(text, "Leonida help text ~BLIP_EMOJI_THUMBS_UP~~n~Press ~INPUT_FRONTEND_ACCEPT~ ~o~orange~s~ ~b~bold~b~"));
    ++called;
}
static void ticker(uintptr_t hud, const char* text)
{
    assert(hud == hud_instance && expected == 3);
    assert(!strcmp(text, "Leonida ticker: our own text in the game feed"));
    ++called;
}
static uint64_t q(const void* buf, unsigned offset)
{
    uint64_t result;
    memcpy(&result, (const unsigned char*)buf + offset, sizeof result);
    return result;
}
static uint32_t d(const void* buf, unsigned offset)
{
    uint32_t result;
    memcpy(&result, (const unsigned char*)buf + offset, sizeof result);
    return result;
}
static const char* str(const void* buf, unsigned offset) { return (const char*)(uintptr_t)q(buf, offset); }
static void timed(uintptr_t hud, void* buf)
{
    assert(hud == hud_instance && expected == 2);
    assert(!strcmp(str(buf, 0x50), "Leonida timed help: 10 s ~BLIP_EMOJI_FIRE~"));
    assert(d(buf, 0x2c) == 0xede11bcf && q(buf, 0x40) == UINT64_C(0x4120000000000004));
    ++called;
}
static void toast(uintptr_t hud, void* buf)
{
    static const uint32_t styles[] = {0x33104e7c, 0xfdeccf42, 0x9840eeb7};
    assert(hud == hud_instance && expected >= 4 && expected <= 6);
    assert(q(buf, 0) == 0xa4fb3d0 && q(buf, 0x10) == 0xa4e36d0);
    assert(((const unsigned char*)buf)[0x7d] == 1 && q(buf, 0x80) == 0x0fffffff);
    assert(q(buf, 0x40) == UINT64_C(0x410000000000000c) && d(buf, 0x2c) == styles[expected - 4]);
    assert(!strcmp(str(buf, 0x90), "Leonida toast"));
    assert(!strcmp(str(buf, 0xa0), "Second line ~INPUT_FRONTEND_ACCEPT~ ~BLIP_EMOJI_FIRE~"));
    ++called;
}
#define GAME_HELP_TEXT help
#define GAME_TICKER_TEXT ticker
#define GAME_TIMED_HELP timed
#define GAME_TOAST toast
#define GAME_NOTIFICATION_BANNER timed
#define GAME_CENTRAL_MESSAGE timed
#define GAME_OBJECTIVE_TEXT help
#define GAME_OBJECTIVE_MANAGER (&hud_instance)
#define NATIVE_0x2138E9FF1666FAAD 0
#define NATIVE_0xD462AAF772414BFB 0
#define NATIVE_0xD884BE07200F2BE8 0
#define nat1(a, b) ((void)(a), (void)(b))
#define nat0(a) ((void)(a))
#include "debug_notification_consumer.h"

int main(void)
{
    for (expected = 1; expected <= 6; ++expected) {
        g_nfReq = (int32_t)expected;
        notification_request();
        assert(called == expected && feedback == expected && g_nfReq == 0);
        notification_request();
        assert(called == expected && feedback == expected);
    }
    ready = 0;
    for (int i = 1; i <= 6; ++i) {
        g_nfReq = i;
        notification_request();
        assert(called == 6 && g_nfReq == 0);
    }
}
