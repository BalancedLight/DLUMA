local mod = dluma.mod()
local binding, active
local function log(message) dluma.log("XUI keybind: " .. message) end
local function reset()
    if not active then return true end
    local a, ae = dluma.hud.reset(active.a, active.screen)
    local b, be = dluma.hud.reset(active.b, active.screen)
    if not a or not b then
        log("restore failed: " .. tostring((ae or be or {}).code))
        return false
    end
    active = nil
    return true
end
local function toggle(_, pressed)
    if not pressed then return end
    if active then
        if reset() then log("restored both element rules") end
        return
    end
    local a = dluma.configuration.get("target_a")
    local b = dluma.configuration.get("target_b")
    local screen = dluma.configuration.get("screen")
    if not a or not b or not screen or a == "" or b == "" or screen == "" or a == b then
        log("choose two different nonempty targets and a screen")
        return
    end
    -- Keep both selectors until reset succeeds, including partial failures.
    active = { a = a, b = b, screen = screen }
    local ok, err = dluma.hud.hide(a, screen)
    if ok then ok, err = dluma.hud.show(b, screen) end
    if not ok then
        log("toggle failed: " .. tostring(err and err.code))
        reset()
        return
    end
    log("hid " .. a .. "; showed " .. b)
end
local function bind()
    local key, err = dluma.configuration.get("toggle_key")
    if type(key) ~= "number" or key < 1 or key > 254 or key % 1 ~= 0 then
        log("invalid binding: " .. tostring(err and err.code)); return
    end
    if binding then
        local ok = mod:off(binding)
        if not ok then log("could not release old binding"); return end
        binding = nil
    end
    binding, err = mod:on_key(tostring(key), toggle)
    if not binding then log("bind failed: " .. tostring(err and err.code)) end
end
mod:on_load(bind)
mod:on_config_changed(function(_, change)
    if change.key == "toggle_key" then bind() else reset() end
end)
mod:on_map_unload(function() reset(); active = nil end)
mod:on_unload(function()
    reset()
    if binding then mod:off(binding); binding = nil end
end)
return mod
