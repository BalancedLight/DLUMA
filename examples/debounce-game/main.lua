-- Use as main.lua of a Player project/map Lua package with game.read.
local mod = dluma.mod()
local refresh

mod:on_map_load(function()
    local err
    refresh, err = dluma.std.debounce_game(0.3, function(latest_press)
        dluma.log("info", "Last F8 press: " .. latest_press .. " ms")
    end)
    if not refresh then dluma.log("warn", err.code) end
end)

mod:on_key("119", function(_, pressed) -- F8
    if pressed and refresh then
        local ok, err = refresh:trigger(dluma.clock.monotonic_ms())
        if not ok then dluma.log("warn", err.code) end
    end
end)

mod:on_map_unload(function() refresh = nil end)
return mod
