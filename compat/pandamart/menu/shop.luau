-- Only the embedded script manager slot receives the private PandaMart API.
local pm, pressed = pandamart, vise.input.pad_just_pressed
local count, last
local function show(text)
    if text ~= last then
        vise.log("PandaMart | " .. text)
        last = text
    end
end

local row, mode, refresh = 0, 1, true
local function close(reason)
    count, row, mode, refresh = nil, 0, 1, true
    pm.stop()
    show(reason)
end

vise.on_tick(function()
    count = count or pm.init()
    if not count then return end
    if pressed("circle") then
        return close(if last == "saving" then "closed" else "cancelled")
    end
    local up, down = pressed("up"), pressed("down")
    local left, right, cross = pressed("left"), pressed("right"), pressed("cross")
    local status = pm.update()
    if status and string.sub(status, 1, 5) == "error" then return close(status) end
    if status then
        refresh = true
        return show(status)
    end
    local op = 0
    if up then row = (row - 1) % count
    elseif down then row = (row + 1) % count
    elseif left then mode = 1
    elseif right then mode = 2
    elseif cross and not refresh then op = mode
    elseif not refresh then return end
    refresh = false
    local name, price, balance, owned, reset = pm.execute(row, op)
    if not name then
        if string.sub(price, 1, 5) == "error" then return close(price) end
        refresh = price == "saving"
        return show(price)
    end
    local verb = if mode == 1 then "buy" else "sell"
    show((reset and "inventory reset | " or "") .. `{verb} {name} ${price} | ${balance}` .. (owned and " | owned" or ""))
end)
vise.on_unload(pm.stop)
