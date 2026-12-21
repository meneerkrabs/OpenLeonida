local v = vise
api_checks = 0
local function check(value)
    api_checks += 1
    assert(value, "api check " .. api_checks)
end
local function unavailable(fn, ...)
    local result, reason = fn(...)
    check(result == nil and reason == "unavailable")
end
local version = v.version()
check(version.version == "0.2.0" and version.abi_major == 1 and version.abi_minor == 10 and version.engine == "luau")
check(v.platform() == "unknown" or v.platform() == "linux" or v.platform() == "windows")
check(v.perf.now_ms() == 1000)
check(v.perf.reset() == nil)
local perf = v.perf.stats()
check(perf.ticks == 0 and perf.total_last_ms == 0 and perf.total_avg_ms == 0 and perf.total_max_ms == 0 and #perf.scripts == 0)
local stats = v.stats()
check(stats.ticks == 0 and stats.scripts_loaded == 1 and stats.active_listeners == 0 and stats.active_timers == 0 and stats.storage_keys == 0)
check(stats.last_tick_us == 0 and stats.max_tick_us == 0 and stats.uptime_ms >= 0)
check(type(v.time.now()) == "number")
check(type(v.time.date("!*t", 0)) == "table")
check(v.time.diff(9.5, 2) == 7.5)
check(not pcall(v.time.diff, math.huge, 0) and not pcall(v.time.date, "!*t", math.huge))
check(not pcall(v.time.now, {year=math.huge}))
check(v.anim.hash("hello") == v.joaat("hello"))
check(v.anim.hash(42) == 42)
check(not pcall(v.anim.hash, -1) and not pcall(v.anim.hash, ""))
check(v.native.resolve("TEST") == "0x000000000000002A" and v.native.resolve("missing") == nil)
check(buffer.tostring(v.memory.read(0x1000, 5)) == "hello")
check(buffer.tostring(v.memory.read("0x1000", 2)) == "he")
check(v.memory.read_string(0x1000) == "hello")
check(v.memory.read(0x1001, 2) == nil and v.memory.read_string(0x1001) == nil)
check(not pcall(v.memory.read, 0x1000, 0) and not pcall(v.memory.read, 0x1000, 4097))
check(v.exports.provide("b", function(x) return x + 1 end) == nil)
check(v.exports.provide("a", function(x) return {value=x} end) == nil)
check(v.exports.has("a") and not v.exports.has("missing"))
check(table.concat(v.exports.list(), ",") == "a,b")
check(v.exports.call("b", 41) == 42 and v.exports.call("a", 7).value == 7)
check(v.exports.provide("b", function() return "new" end) == nil and v.exports.call("b") == "new")
local found, message = pcall(v.exports.call, "missing")
check(not found and string.find(message, "vise.exports.call: no script provides 'missing'", 1, true))
check(v.exports.revoke("a") and not v.exports.revoke("a") and not v.exports.has("a"))
v.exports.provide("recur", function(n)
    if n == 1 then return true end
    return v.exports.call("recur", n-1)
end)
local success, err = pcall(v.exports.call, "recur", 9)
check(not success and string.find(err, "depth limit", 1, true))
check(v.exports.call("recur", 8))
check(v.exports.revoke("recur") and v.exports.revoke("b") and #v.exports.list() == 0)
check(not v.weapon.is_available())
local weapons = v.weapon.catalog()
check(not weapons.available and weapons.count == 0 and weapons.capacity == 0 and #weapons.weapons == 0)
local ammo = v.weapon.ammo_catalog()
check(not ammo.available and ammo.count == 0 and ammo.capacity == 0 and #ammo.ammo == 0)
check(v.weapon.find("missing") == nil and v.weapon.default_ammo("missing") == nil)
check(not v.item.is_available() and not v.item.is_registered("missing") and #v.item.list_registered() == 0)
local ok, reason = v.item.register_wheel_item({})
check(ok == false and reason == "item catalog unavailable")
check(not v.shop.is_available() and v.shop.observed_count() == 0 and #v.shop.observed_collections() == 0)
for _, fn in {v.shop.add_item, v.shop.remove_item, v.shop.clear} do
    ok, reason = fn()
    check(ok == false and reason == "shop catalog unavailable")
end
check(not v.spawn.available() and not v.spawn.is_enabled() and v.spawn.stats() == nil)
check(v.spawn.clear() == 0 and not v.spawn.remove(1))
for _, fn in {v.spawn.set_enabled, v.spawn.add_rule, v.spawn.on_spawn, v.spawn.on_ped, v.spawn.on_vehicle} do
    ok, reason = fn()
    check(ok == false and reason == "spawn interception bridge unavailable")
end
check(v.gameui.generation() == 0 and v.menu.poll_cmd() == nil)
check(#v.vehicle_addons.list() == 0 and not v.vehicle_addons.has("missing"))
-- Bezoek ook de geneste tabellen en de oudere phone_contact_* aliassen.
local stubs = 0
local function check_stubs(tab, skip)
    check(table.isfrozen(tab))
    for _, member in tab do
        if type(member) == "table" then
            check_stubs(member, skip)
        elseif not skip[member] then
            unavailable(member)
            stubs += 1
        end
    end
end
check_stubs(v.gameui, {
    [v.gameui.available] = true, [v.gameui.status] = true,
    [v.gameui.generation] = true, [v.gameui.phone.is_open] = true,
})
check_stubs(v.anim, {[v.anim.hash] = true})
for _, tab in {v.story, v.wardrobe, v.subtitle} do check_stubs(tab, {}) end
for _, fn in {v.menu.sync, v.native.interface_call, v.wait} do
    unavailable(fn)
    stubs += 1
end
check(stubs == 126)
for _, tab in {v, v.exports, v.perf, v.memory, v.weapon, v.item, v.shop, v.spawn, v.vehicle_addons, v.menu, v.time, v.native} do
    check(table.isfrozen(tab))
end

check(v.time.diff(1.25) == 1.25 and v.time.diff(-1, nil) == -1)
check(v.time.now({year=1970, month=1, day=1, hour=0}) == 0)
check(not pcall(v.time.now, {year=1969, month=12, day=31}))
check(not pcall(v.time.now, {year=2000, month=1, day=1, sec=1000001}))
check(not pcall(v.time.diff, 0, 0/0) and not pcall(v.time.date, "!*t", -1e16))
check(v.anim.hash("  0XDeAdBeEf\t") == 0xdeadbeef and v.anim.hash(" Hi ") == v.joaat("hi"))
check(not pcall(v.anim.hash, "0x100000000") and not pcall(v.anim.hash, "a\0b"))
check(not pcall(v.anim.hash, 1.5) and not pcall(v.anim.hash, 0/0))
check(v.memory.read_string(0x1002) == nil)
check(buffer.tostring(v.memory.read("4096", 1)) == "h")
for _, addr in {-1, 0.5, 0/0, math.huge, 2^64, "0x", "0x10000000000000000", "x"} do
    check(not pcall(v.memory.read_string, addr))
end
for _, size in {"1", 1.5, 0/0, math.huge} do
    check(not pcall(v.memory.read, 4096, size))
end
check(not pcall(v.weapon.find, {}) and not pcall(v.vehicle_addons.has, false))
check(not pcall(v.spawn.on_spawn, function() end, "unknown"))

local e = v.exports
local original = {nested={1}}
local saved
e.provide("copy", function(t)
    saved = t
    t.nested[1] = 2
    return t, nil, t
end)
local a, b, c = e.call("copy", original)
check(original.nested[1] == 1 and a.nested[1] == 2 and b == nil)
a.nested[1] = 3
check(c.nested[1] == 2 and saved.nested[1] == 2)
check(not pcall(e.call, "copy", function() end))
e.provide("copy", function() error("callee failed") end)
local called, failure = pcall(e.call, "copy")
check(not called and string.find(failure, "callee failed", 1, true))
e.provide("copy", function(...) return ... end)
check(select("#", e.call("copy", unpack(table.create(16, 1)))) == 16)
check(not pcall(e.call, "copy", unpack(table.create(17, 1))))
e.provide("copy", function() return unpack(table.create(17, 1)) end)
check(not pcall(e.call, "copy"))
e.provide("copy", function() return function() end end)
check(not pcall(e.call, "copy") and e.revoke("copy"))
for _, name in {"", "a\0b", string.rep("a", 129)} do
    check(not pcall(e.provide, name, function() end))
end
for i = 64, 1, -1 do e.provide(tostring(i), function() end) end
check(#e.list() == 64 and not pcall(e.provide, "extra", function() end))
e.provide("1", function() return 1 end)
check(e.call("1") == 1 and #e.list() == 64)

v.events.on("api", function() end)
v.storage.set("key", 1)
v.timer.after(1000, function() end)
local ticks = 0
v.on_tick(function()
    ticks += 1
    local s, p = v.stats(), v.perf.stats()
    check(s.ticks == ticks and p.ticks == ticks)
    check(s.active_listeners == 1 and s.storage_keys == 1 and s.active_timers == 1)
    check(s.max_tick_us == 250000 and p.total_max_ms == 250)
    if ticks == 1 then
        check(s.uptime_ms == 0 and s.last_tick_us == 250000 and p.total_avg_ms == 250)
    else
        check(s.uptime_ms == 125 and s.last_tick_us == 125000)
        check(p.total_last_ms == 125 and p.total_avg_ms == 187.5)
        v.perf.reset()
        check(v.perf.stats().ticks == 0 and v.stats().ticks == 2 and v.stats().max_tick_us == 250000)
    end
end)
