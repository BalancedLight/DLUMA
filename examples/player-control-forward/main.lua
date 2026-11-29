local mod = dluma.mod()
local sampler

mod:on_map_load(function()
    local remaining = 15
    local problem
    sampler, problem = dluma.timer.every_game(0.20, function()
        local direction, err = dluma.player.control_forward()
        remaining = remaining - 1
        if direction and dluma.map.is_current(direction.map_generation) then
            dluma.log("info", string.format("Control forward: %.3f %.3f %.3f (map %d)",
                direction.x, direction.y, direction.z, direction.map_generation))
        elseif remaining > 0 and (not err or err.retryable) then
            return
        elseif err then
            dluma.log("info", "Control direction not sampled: " .. err.code)
        end
        dluma.timer.cancel(sampler)
        sampler = nil
    end)
    if not sampler then dluma.log("info", "Control direction timer unavailable: " .. problem.code) end
end)

mod:on_map_unload(function()
    if sampler then dluma.timer.cancel(sampler); sampler = nil end
end)
return mod
