local n = 0
vise.events.on("frame", function(dt)
    assert(dt == 0.125)
    n += 1
    vise.log(tostring(n))
end)
vise.on_tick(function(dt)
    vise.events.emit("frame", dt)
end)
