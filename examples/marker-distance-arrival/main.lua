local mod = dluma.mod()
local markers = {"BridgeCheckpoint", "CourtyardCheckpoint"}
local distance_timer, arrival_watch

local function stop()
    if distance_timer then dluma.timer.cancel(distance_timer); distance_timer = nil end
    if arrival_watch then arrival_watch:cancel(); arrival_watch = nil end
end

mod:on_map_load(function()
    local attempts = 0
    local err
    distance_timer, err = dluma.timer.every_game(0.25, function()
        local sample, problem = dluma.std.nearest_named_marker(markers, "ModelObject")
        attempts = attempts + 1
        if sample and dluma.map.is_current(sample.map_generation) then
            dluma.log("info", string.format("Nearest marker: %s (%.2f world units)", sample.name, sample.distance))
        elseif attempts < 16 and (not problem or problem.retryable) then
            return
        else
            dluma.log("info", "Nearest marker not sampled: " .. (problem and problem.code or "not_found"))
        end
        dluma.timer.cancel(distance_timer)
        distance_timer = nil
    end)
    if not distance_timer then dluma.log("info", "Distance timer unavailable: " .. err.code) end

    arrival_watch, err = dluma.std.watch_marker_range {
        name = markers[1],
        expected_class = "ModelObject",
        interval = 0.25,
        enter_radius = 4,
        exit_radius = 5,
        enter_vertical_tolerance = 1.25,
        exit_vertical_tolerance = 1.5,
        on_enter = function(_, marker)
            dluma.log("info", "Arrived at " .. marker)
            arrival_watch:cancel()
            arrival_watch = nil
        end,
        on_error = function(_, problem)
            dluma.log("info", "Arrival watch ended: " .. problem.code)
            arrival_watch = nil
        end,
    }
    if not arrival_watch then dluma.log("info", "Arrival watch unavailable: " .. err.code) end
end)

mod:on_map_unload(stop)
return mod
