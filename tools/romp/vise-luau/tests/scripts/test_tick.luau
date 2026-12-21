assert(type(n) == "number" and n == 20)
assert(type(enabled) == "boolean" and enabled)
assert(type(label) == "string" and label == "22")
counter = 0
function tick(dt)
    counter += 1
    return counter + dt
end
return c_add(n, tonumber(label))
