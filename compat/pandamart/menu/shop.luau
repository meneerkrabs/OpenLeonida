-- Only the embedded script manager slot receives the private PandaMart API.
local pm, pressed = pandamart, vise.input.pad_just_pressed
local count, row, mode, refresh

vise.on_tick(function()
    if not count then
        count = pm.init()
        if not count then return end
        row, mode, refresh = 0, 1, true
    end
    local cancel = pressed("circle")
    local up, down = pressed("up"), pressed("down")
    local left, right, cross = pressed("left"), pressed("right"), pressed("cross")
    -- nil closes focus, false waits for I/O, true permits input.
    local ready = pm.update(cancel)
    if ready == nil then count = nil; return end
    if not ready then refresh = true; return end

    local trade = false
    if up then row = (row - 1) % count
    elseif down then row = (row + 1) % count
    elseif left then mode = 1
    elseif right then mode = 2
    elseif cross and not refresh then trade = true
    elseif not refresh then return end
    local shown = pm.execute(row, mode, trade)
    if shown == nil then count = nil end
    refresh = not shown
end)
vise.on_unload(pm.stop)
