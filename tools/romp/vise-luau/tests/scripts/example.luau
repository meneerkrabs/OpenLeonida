local n = 0
vise.on_tick(function(dt)
    n += 1
    vise.log(tostring(n))
end)
