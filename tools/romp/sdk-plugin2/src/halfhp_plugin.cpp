// vise-halfhp, PS5-portbare variant van weedude12/vise-halfhp (MIT).
// Wijziging t.o.v. de PC-plugin: geen <windows.h>, geen INI/GetPrivateProfileString;
// configuratie komt uit VISE_HALFHP_RATIO (host-test) of de latere PS5-runtimeconfig.
// De repair_max-optie uit de PC-versie is op verzoek weggelaten.

#include <vise.hpp>
#include <vise_game.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <string_view>

namespace {

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{};
    float ratio = 0.5f;
    std::int32_t game_max = 0; // laatst gelogde game-max
};

State g{};

void logf(vise_log_level_t level, const char* fmt, std::int32_t a, std::int32_t b, std::int32_t c)
{
    std::array<char, 200> buf{};
    const int n = std::snprintf(buf.data(), buf.size(), fmt, a, b, c);
    if (n > 0) {
        const auto len = static_cast<std::size_t>(n) < buf.size() ? static_cast<std::size_t>(n) : buf.size() - 1u;
        g.host.log(level, std::string_view(buf.data(), len));
    }
}

float read_ratio()
{
    const char* value = std::getenv("VISE_HALFHP_RATIO");
    float r = 0.5f;
    if (value && *value) {
        char* end = nullptr;
        const float parsed = std::strtof(value, &end);
        if (end != value) r = parsed;
    }
    if (!std::isfinite(r)) return 0.5f;
    return r < 0.1f ? 0.1f : (r > 1.0f ? 1.0f : r);
}

void VISE_CALL on_tick(void*, double)
{
    try {
        if (!g.host) return;
        const vise::game::NativeInvoker inv(g.host);
        if (!inv.ready()) return;
        const auto ped = vise::game::Player::local(inv).ped();
        if (!ped.valid() || !ped.exists() || ped.is_entity_dead()) return;

        const std::int32_t max = ped.max_health();
        if (max <= 0) return;

        std::int32_t cap = static_cast<std::int32_t>(std::lround(static_cast<double>(max) * g.ratio));
        if (cap < 1) cap = 1;
        if (max != g.game_max) {
            g.game_max = max;
            logf(VISE_LOG_INFO, "halfhp: game max health %d, health capped at %d (health now %d)", max, cap, ped.health());
        }
        if (ped.health() > cap)
            (void)ped.set_health(cap);
    } catch (...) {
        // Nooit een exception over de C-ABI laten gaan.
    }
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        const vise::Host api(host);
        if (const auto status = api.check(); status != VISE_OK) return status;
        if (g.host) return VISE_ERR_ALREADY_REGISTERED;
        if (!api.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
        if (const auto status = vise::fill_info(info, "vise-halfhp", "1.0.0-ps5", "VISE/PS5-port"); status != VISE_OK)
            return status;
        g = State{};
        g.host = api;
        g.ratio = read_ratio();
        vise_handle_t handle{};
        if (const auto status = api.register_tick(&on_tick, nullptr, &handle); status != VISE_OK) {
            g = State{};
            return status;
        }
        g.tick = handle;
        logf(VISE_LOG_INFO, "halfhp: loaded, max health x %d/100%.0d%.0d",
             static_cast<std::int32_t>(std::lround(g.ratio * 100.0f)), 0, 0);
        return VISE_OK;
    } catch (...) {
        g = State{};
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g.host || g.host.get() != host) return;
        if (vise_handle_valid(g.tick)) (void)g.host.unregister_tick(g.tick);
        g = State{};
    } catch (...) {
        g = State{};
    }
}
