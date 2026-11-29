-- Project-scope Workshop Lua. Change these to match the authored HUD.
local screen = "HUD.xui"
local path = "/WorkshopEffects/OverlayGroup/I_Overlay"
local frame = "ShowOverlay"

local mod = dluma.mod()
local node, selector_error
if path:sub(1,1) == "/" then
    node, selector_error = dluma.xui.element(screen,path)
end

local owns_rule = false
local function accepted(action)
    dluma.log("info","workshop overlay: " .. action .. " accepted")
end

local function skipped(action,err)
    local code = err and err.code or "unconfirmed"
    dluma.log("warn","workshop overlay: " .. action .. " skipped (" .. code .. ")")
end

local function release(explicit)
    if not owns_rule then
        if explicit then dluma.log("info","workshop overlay: nothing to release") end
        return
    end
    local ok,err = node:reset_visibility()
    if ok then
        owns_rule = false
        accepted("release")
    else
        skipped("release",err)
    end
end

local function set_visible(visible)
    local action = visible and "show" or "hide"
    if not node then
        skipped(action,selector_error or {code="invalid_exact_path"})
        return false
    end
    local ok,err = node:set("visible",visible)
    if not ok then
        skipped(action,err)
        release(false)
        return false
    end
    owns_rule = true
    return true
end

assert(mod:handle("show-static",function()
    if set_visible(true) then accepted("show") end
end))

assert(mod:handle("play",function()
    if not set_visible(true) then return end
    local ok,err = node:play_animation(frame)
    if ok then
        accepted("play")
    else
        -- Leave the quest running. Never retry an uncertain timeline call.
        skipped("play",err)
        release(false)
    end
end))

assert(mod:handle("hide",function()
    if set_visible(false) then accepted("hide") end
end))

assert(mod:handle("release",function() release(true) end))

local function clear_local_rule()
    -- The game service retires visibility rules at scope teardown. Do not
    -- issue calls against an old or not-yet-loaded screen from these events.
    owns_rule = false
end
mod:on_map_load(clear_local_rule)
mod:on_map_unload(clear_local_rule)
mod:on_unload(clear_local_rule)

return mod
