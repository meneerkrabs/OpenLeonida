local newShop = ...
local function receipt(execute, command, price, balance, owned)
    local r, err = execute(command)
    assert(r and not err, command .. ": " .. tostring(err))
    assert(r.price == price and r.balance == balance and r.owned == owned, command)
end

local function fails(execute, command, expected)
    local r, err = execute(command)
    assert(not r and err == expected, command .. ": expected " .. expected .. ", got " .. tostring(err))
end

-- catalog.rs: price_lookup_uses_the_right_fallback_and_replaces_previous_ini (quotes only).
local execute = newShop(1500)
receipt(execute, "price CAT", 1500, 1500, false)
receipt(execute, "price Bmx", 5400, 1500, false)
receipt(execute, "price yakuruna", 7500000, 1500, false)
receipt(execute, "price dibnah", 6000000, 1500, false)
receipt(execute, "price dealer_743D4F54", 45, 1500, false) -- 24 rounds, not 24 charges
receipt(execute, "price dealer_9519b992", 1850, 1500, false)
for _, key in {"missing", "sleep_hours", "dealer_00000000", "dealer_6370187", "dealer_+3701876", "dealer_63701876a", "c.t", "ca"} do
    fails(execute, "price " .. key, "UnknownItem")
end

local prices = {cat = 0, BMX = 0, dealer_743d4F54 = 0, yakuruna = 7, yakuruna_yacht = 3, unsold_vehicle = 1}
local custom = newShop(0, prices)
prices.cat = 50 -- prices are fixed at session creation
for _, key in {"cat", "bmx", "dealer_743d4f54"} do
    receipt(custom, "price " .. key, 0, 0, false)
end
receipt(custom, "price airbus", 1, 0, false)
receipt(custom, "price yakuruna", 7, 0, false)
receipt(custom, "price dibnah", 6000000, 0, false)
local reset = newShop(0, {yakuruna_yacht = 3, dibnah_yacht = 4, cat = 30})
receipt(reset, "price yakuruna", 3, 0, false)
receipt(reset, "price dibnah", 4, 0, false)
receipt(reset, "price cat", 30, 0, false)
receipt(reset, "price dealer_743d4f54", 45, 0, false)
receipt(reset, "price bmx", 5400, 0, false)
assert(not pcall(newShop, -1))
assert(not pcall(newShop, 4294967296))
assert(not pcall(newShop, 30, {missing = 0}))
assert(not pcall(newShop, 30, {cat = -1}))
assert(not pcall(newShop, 30, {bmx = 1.5}))

-- shop.rs: buy_and_sell_at_the_same_test_price_once_per_key
local trade = newShop(30, {cat = 20, bmx = 0, dealer_743d4f54 = 10})
receipt(trade, "price cat", 20, 30, false)
receipt(trade, " buy CAT  ", 20, 10, true)
fails(trade, "buy cat", "AlreadyOwned")
receipt(trade, "buy dealer_743d4f54", 10, 0, true)
receipt(trade, "buy bmx", 0, 0, true)
receipt(trade, "sell bmx", 0, 0, false)
receipt(trade, "sell DEALER_743D4F54", 10, 10, false)
receipt(trade, "sell cat", 20, 30, false)
fails(trade, "sell cat", "NotOwned")
receipt(trade, "price cat", 20, 30, false)

-- shop.rs: failures_do_not_change_either_side_of_a_trade
local limited = newShop(1500)
for _, command in {"", "buy", "buy cat dog", "sell cat 10", "give cat"} do
    fails(limited, command, "BadCommand")
end
for _, command in {"buy missing", "sell sleep_hours", "buy dealer_00000000"} do
    fails(limited, command, "UnknownItem")
end
fails(limited, "buy dog", "InsufficientFunds")
fails(limited, "sell dog", "NotOwned")
receipt(limited, "buy cat", 1500, 0, true)
receipt(limited, "sell cat", 1500, 1500, false)
fails(newShop(0), "sell cat", "NotOwned")

-- A fallback shares the price but not the ownership slot.
local yachts = newShop(4294967295, {dibnah_yacht = 0})
receipt(yachts, "buy dibnah", 0, 4294967295, true)
receipt(yachts, "price dibnah_yacht", 0, 4294967295, false)
receipt(yachts, "buy yakuruna", 7500000, 4287467295, true)
receipt(yachts, "sell yakuruna", 7500000, 4294967295, false)
