-- Project-scoped Player Lua example, game.read + player.read.
local mod = dluma.mod()
local watch

mod:on_map_load(function()
    local err
    watch, err = dluma.std.watch_player_alive {
        interval = 0.25,
        on_change = function(sample)
            local state = sample.alive and "alive" or "acting dead"
            dluma.log("info", "Observed player state: " .. state)
        end,
        on_error = function(problem)
            dluma.log("warn", "Player-state watch stopped: " .. problem.code)
        end,
    }
    if not watch then dluma.log("warn", err.code) end
end)

mod:on_map_unload(function()
    if watch then watch:cancel(); watch = nil end
end)
return mod
