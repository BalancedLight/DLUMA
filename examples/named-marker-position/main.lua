local mod = dluma.mod()
local sampler

mod:on_map_load(function()
    local tries = 0
    local problem
    sampler, problem = dluma.timer.every_game(0.25, function()
        local point, err = dluma.world.marker_position("FinaleArrival", "ModelObject")
        tries = tries + 1
        if point and dluma.map.is_current(point.map_generation) then
            dluma.log("info", string.format("Finale arrival: %.2f %.2f %.2f", point.x, point.y, point.z))
        elseif tries < 16 and (not err or err.retryable) then
            return
        elseif err then
            dluma.log("info", "Finale arrival not sampled: " .. err.code)
        end
        dluma.timer.cancel(sampler)
        sampler = nil
    end)
    if not sampler then dluma.log("info", "Marker timer unavailable: " .. problem.code) end
end)

mod:on_map_unload(function()
    if sampler then dluma.timer.cancel(sampler); sampler = nil end
end)
return mod
