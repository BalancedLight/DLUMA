local registry = dluma.std.new_skill_registry()
local tree = assert(registry.register({
    id="lab:magic",label="Magic",skills={
        {id="spark",label="Spark"},
        {id="ward",label="Ward",requires={"spark"},cost=1}
    }
}, {100}, {ranks={spark=1}}))
assert(tree.set_use_handler("spark", function() return 25 end))

local root = "ApiLabMagicOverlay"
local values, failing = {}, root .. "/XP/Fill02"
local function paint(path, visible)
    if path == failing then return nil, {code="not_ready"} end
    values[path] = visible
    return true
end
local overlay = new_magic_overlay(tree, {
    show=function(path) return paint(path,true) end,
    hide=function(path) return paint(path,false) end,
    reset=function(path) values[path]=nil; return true end,
})

assert(tree.use_skill("spark"))
assert(overlay.refresh() and next(values)==nil)
local opened, problem = overlay.toggle()
assert(not opened and problem.code=="not_ready" and not values[root])
failing = nil
assert(overlay.toggle() and overlay.is_open() and values[root])
assert(values[root .. "/XP/Fill02"] and not values[root .. "/XP/Fill03"])
assert(values[root .. "/Spark/Active"] and values[root .. "/Ward/Locked"] and values[root .. "/Points/Zero"])
assert(tree.set_enabled("spark",false) and overlay.refresh())
assert(values[root .. "/Spark/Disabled"] and not values[root .. "/Spark/Active"])
assert(tree.set_enabled("spark",true))
for _=1,3 do assert(tree.use_skill("spark")) end
assert(overlay.refresh())
assert(values[root .. "/XP/Fill08"] and values[root .. "/Ward/Available"] and values[root .. "/Points/One"])
assert(tree.unlock("ward") and overlay.refresh())
assert(values[root .. "/Ward/Learned"] and not values[root .. "/Ward/Available"] and values[root .. "/Points/Zero"])
assert(overlay.toggle() and not overlay.is_open() and not values[root])
assert(tree.snapshot().skills.ranks.ward==1)
assert(overlay.close() and next(values)==nil)
assert(registry.close())
