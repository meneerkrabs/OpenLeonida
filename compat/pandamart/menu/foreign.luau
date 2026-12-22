-- A provider file named shop.luauc must not inherit the built-in capability.
assert(pandamart == nil)
vise.log("PandaMart | forged")
vise.on_tick(function()
    assert(not vise.input.pad_is_down("cross"))
end)
