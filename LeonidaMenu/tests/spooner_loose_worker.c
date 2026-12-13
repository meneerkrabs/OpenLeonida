/* Reuse the existing host fake creator and model stream, not its assertions. */
#define main loose_map_fixture_main
#include "map_loader_worker.c"
#undef main

static void call(int i, uint64_t handler, int slots, const uint64_t* args)
{
    assert(i < fx_host_count && fx_host_calls[i].handler == handler && fx_host_calls[i].slots == slots);
    assert(!memcmp(fx_host_calls[i].args, args, (size_t)slots * sizeof *args));
}

int main(void)
{
    configure();
    g_spoonerFreeze = 1;
    float pos[3] = {12.5f, 22.0f, 30.0f};
    assert(!spooner_spawn_request_loose_at(MODEL, (const float[]){NAN, 1, 2}));
    assert(spooner_spawn_request_loose_at(MODEL, pos));
    assert(!spooner_spawn_request_loose_at(MODEL, pos));
    pos[0] = 100.0f; /* queued position is copied, not borrowed */
    for (int i = 0; i < 4; ++i) frame(1);
    assert(creates == 1 && adoptions == 1);
    uint32_t xyz[3];
    memcpy(xyz, raw + 0x40, sizeof xyz);
    assert(xyz[0] == 0x41480000u && xyz[1] == 0x41b00000u && xyz[2] == 0x41f00000u);
    const uint64_t model[] = {MODEL};
    call(0, 0x70d1c90, 1, model);
    call(1, 0x70d1e10, 1, model);
    call(2, 0x70d0cd0, 1, model);
    call(3, 0x70d6590, 1, model);
    call(4, 0x701cdb0, 4, (uint64_t[]){0xaaaa, 0xbbbb, 0, 0});
    call(5, 0x6f641e0, 3, (uint64_t[]){0xaaaa, 0xbbbb, 1});
    assert(fx_host_count == 6); /* no map transform calls */
    return 0;
}
