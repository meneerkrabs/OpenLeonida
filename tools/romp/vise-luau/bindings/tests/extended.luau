local v, t, i, s, e = vise, vise.timer, vise.input, vise.storage, vise.events
checks = 0
local function check(ok)
    assert(ok, "extended check " .. (checks + 1))
    checks += 1
end
for _, tab in {t, s, e, v.time, v.ui, v.audio, v.gameui.phone} do check(table.isfrozen(tab)) end
check(v.joaat("OFF") == 0x077E9145)
check(v.joaat_lit("OFF") == 0x7578647F)
check(v.mm3_64("ADDER") == "0xB2106F480E0DA5D6")
check(v.mm3_64("Prop_Am_CS_Construction_Lift_01a_Anim") == "0x2C99CD370F6D3C78")
check(v.mm3_64("A\\B") == v.mm3_64("a/b"))
check(v.mm3_64("") == "0x0000000000000000")
check(v.native.call("TEST", "->u32") == 123)
check(v.time.clock() == 1.25)
check(i.is_key_down(119) and not i.is_key_down(-1) and not i.is_key_down(256))
check(i.is_down("F8") and i.is_down(119) and not i.is_down("?") and not i.is_down(119.5))
check(not i.just_pressed("F8") and not i.pad_just_pressed("LB"))
check(i.pad_connected() and i.pad_name()=="name" and i.pad_backend()=="backend" and i.pad_type()=="type")
check(not v.gameui.phone.is_open() and v.ui.available()==false)
local w,h = v.ui.viewport_size()
check(w==0 and h==0)
local function stubs(tab, names)
    for name in string.gmatch(names, "%S+") do
        local value, reason = tab[name]()
        check(value == nil and reason == "unavailable")
    end
end
stubs(v.ui, [[on_menu on_hud window text button checkbox slider_float slider_int separator same_line
    push_color pop_color draw_rect draw_text draw_line draw_image load_font push_font pop_font
    measure_text canvas_create canvas_update canvas_draw canvas_destroy push_clip_rect pop_clip_rect
    draw_rect_outline draw_game_atlas]])
stubs(v.audio, [[play play_at move stop playing listener bank_register bank_loaded bank_unregister
    engine_bind engine_unbind]])
local data = {a = {true, "two", 3}}
check(s.set("z", data) and s.set("a", false))
data.a[1] = false
local value = s.get("z")
check(value.a[1] and value.a[2]=="two" and value.a[3]==3)
value.a[2] = "changed"
check(s.get("z").a[2]=="two" and s.get("a")==false)
check(table.concat(s.keys(), ",")=="a,z")
check(s.remove("a") and not s.remove("a") and s.get("a")==nil)
check(s.set("missing", nil) and s.set("z", nil) and s.get("z")==nil)
local cyclic = {}
cyclic.self = cyclic
for _, bad in {cyclic, {1, x=1}, {[3]=1}, math.huge, "a\0b", function() end} do
    check(not pcall(s.set, "bad", bad))
end
check(not pcall(s.get, "") and not pcall(s.remove, "a\0b") and not pcall(s.set, string.rep("x",129),1))
for k=1,256 do assert(s.set(tostring(k),k)) end
check(not s.set("extra",1) and s.set("1", 2) and #s.keys()==256)
check(s.clear() and #s.keys()==0)
local token
token = e.on("vise.mods.restore_all", function(payload)
    check(payload.n == 1 and e.off(token))
    payload.n = 2
end)
local payload = {n=1}
check(e.emit("vise.mods.restore_all", payload)==1 and payload.n==1)
check(e.emit("vise.mods.restore_all")==0 and not e.off(token))
check(not pcall(t.after,-1,print) and not pcall(t.every,0/0,print) and not pcall(t.after,86400001,print))
for k=1,64 do assert(t.after(1,print)) end
check(not pcall(t.after,1,print) and t.clear()==64 and t.clear()==0)
local count, repeats = 0, 0
sequence = ""
local other
t.after(0,function()
    check(t.cancel(other) and not t.cancel(other))
    t.after(0,function() sequence ..= "X" end)
end)
other = t.after(0,function() error("cancelled timer fired") end)
local rep
rep = t.every(0,function()
    repeats += 1
    if repeats == 3 then check(t.cancel(rep)) end
end)
v.on_tick(function(dt)
    count += 1
    sequence ..= "A"
    check(dt == 0.25 and repeats==math.min(count,3))
    check(v.time.clock()==1.25+dt*count)
    local edge = count==1 or count==4
    check(i.just_pressed("F8")==edge and i.just_pressed(119)==edge)
    check(i.pad_just_pressed("LB")==edge and i.pad_just_pressed("LB")==edge)
    check(not pcall(v.on_tick,print))
end)
v.register_tick(function() sequence ..= "B" end)
v.on_unload(function(reason) check(reason=="reload") sequence ..= "1" end)
v.on_unload(function() sequence ..= "2" end)
