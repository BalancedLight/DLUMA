local mod = dluma.mod()
local sampler

mod:on_map_load(function()
    local attempts = 0
    local problem
    sampler, problem = dluma.timer.every_game(0.2, function()
        attempts = attempts + 1
        local position, err = dluma.player.position()
        if position and dluma.map.is_current(position.map_generation) then
            dluma.log("info", string.format("Local player position: %.2f %.2f %.2f (map %d)",
                position.x, position.y, position.z, position.map_generation))
        elseif attempts < 15 and (not err or err.retryable) then
            return
        elseif err then
            dluma.log("info", "Player position not sampled: " .. err.code)
        end
        dluma.timer.cancel(sampler)
        sampler = nil
    end)
    if not sampler then dluma.log("info", "Position timer unavailable: " .. problem.code) end
end)

mod:on_map_unload(function()
    if sampler then dluma.timer.cancel(sampler); sampler = nil end
end)
return mod
