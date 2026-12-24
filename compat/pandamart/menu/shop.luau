-- Only the embedded script manager slot receives the private PandaMart API.
local pm, pressed = pandamart, vise.input.pad_just_pressed
local categories, category, count, row, mode, refresh
local page = 12

vise.on_tick(function()
    if not categories then
        categories = pm.init()
        if not categories then return end
        category, count, row, mode, refresh = 0, nil, 0, 1, true
    end
    local cancel = pressed("circle")
    local prev, next = pressed("l1"), pressed("r1")
    local up, down = pressed("up"), pressed("down")
    local left, right, cross = pressed("left"), pressed("right"), pressed("cross")
    -- nil closes focus, false waits for I/O, true permits input.
    local ready = pm.update(cancel)
    if ready == nil then categories = nil; return end
    if not ready then refresh = true; return end

    local trade = false
    if not count then -- Publish the initial quote before accepting any input.
        row = 0
    elseif prev or next then
        category = (category + (if prev then -1 else 1)) % categories
        row, mode = 0, 1
    elseif up then row = (row - 1) % count
    elseif down then row = (row + 1) % count
    elseif category ~= 0 and (left or right) then
        -- Jump to the first row of the previous/next page, including a short last page.
        local first = row - row % page
        if left then row = if first == 0 then count - 1 - (count - 1) % page else first - page
        else row = if first + page >= count then 0 else first + page end
    elseif left then mode = 1
    elseif right then mode = 2
    elseif cross and not refresh and (category == 0 or mode == 1) then trade = true
    elseif not refresh then return end
    local shown, rows = pm.execute(category, row, mode, trade)
    if shown == nil then categories = nil end
    if rows then count = rows end
    refresh = not shown
end)
vise.on_unload(pm.stop)
