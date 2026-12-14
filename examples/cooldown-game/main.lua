-- Project-scoped Player Lua example. Put your sensor effect in the callback.
local mod = dluma.mod()
local gate

mod:on_map_load(function()
    local err
    gate, err = dluma.std.cooldown_game(0.75, function(pressed_at)
        dluma.log("info", "Accepted F8 at " .. pressed_at .. " ms")
    end)
    if not gate then dluma.log("warn", err.code) end
end)

mod:on_key("119", function(_, pressed) -- F8
    if pressed and gate then
        local accepted, err = gate:trigger(dluma.clock.monotonic_ms())
        if accepted == nil then dluma.log("warn", err.code) end
    end
end)

mod:on_map_unload(function() gate = nil end)
return mod
