-- The disposable Lab has a single flat floor at the authored MapStart height.
return function(map, award_observed, request_landing, report)
    local game, world, player, timer, std = dluma.map, dluma.world, dluma.player, dluma.timer, dluma.std
    local checkpoint, readiness, watch, pending
    local closed, saw_death = false, false

    local function current()
        return not closed and game.is_current(map) == true
    end

    local function below_checkpoint(point)
        if not point or not checkpoint or point.map_generation ~= map.map_generation then return false end
        local dx, dz = point.x - checkpoint.x, point.z - checkpoint.z
        return dx * dx + dz * dz <= 1 and point.y <= checkpoint.y - 1
    end

    local function cancel_pending()
        if not pending then return end
        timer.cancel(pending)
        pending = nil
    end

    local function close()
        if closed then return end
        closed = true
        cancel_pending()
        if readiness then readiness:cancel() end
        if watch then watch:cancel() end
    end

    local function attempt_landing()
        pending = nil
        if not current() or not award_observed() then return end
        local marker = world.marker_position("MapStart", "SpawnPoint")
        if not marker or marker.map_generation ~= map.map_generation
            or marker.x ~= checkpoint.x or marker.y ~= checkpoint.y or marker.z ~= checkpoint.z then return end
        local vitals = player.vitals()
        if not vitals or not vitals.alive or vitals.health <= 0 or vitals.map_generation ~= map.map_generation then return end
        local position = player.position()
        if not below_checkpoint(position) then return end
        local queued, issue = request_landing()
        if queued then
            report(("floor recovery queued generation=%d y=%.2f"):format(map.map_generation, position.y))
        else
            report("floor recovery refused " .. tostring(issue and issue.code), "warn")
        end
    end

    local issue
    watch, issue = std.watch_player_alive {
        interval = 0.25,
        on_change = function(sample, previous_alive)
            if not current() or sample.map_generation ~= map.map_generation then return end
            if not sample.alive then
                cancel_pending()
                saw_death = previous_alive == true and sample.health <= 0
                return
            end
            if previous_alive ~= false or not saw_death then return end
            saw_death = false
            if not checkpoint or not award_observed() or not below_checkpoint(player.position()) then return end
            local schedule_error
            pending, schedule_error = timer.after_game(0.25, attempt_landing)
            if not pending then report("floor recovery timer " .. tostring(schedule_error and schedule_error.code), "warn") end
        end,
        on_error = function(problem)
            report("floor recovery alive watch " .. tostring(problem and problem.code), "warn")
            close()
        end,
    }
    if not watch then return nil, issue end

    readiness, issue = std.wait_ready(map, function()
        local marker, problem = world.marker_position("MapStart", "SpawnPoint")
        if marker and marker.map_generation == map.map_generation then return marker end
        if not marker and problem and (problem.retryable or problem.code == "not_found"
            or problem.code == "world_index_not_ready" or problem.code == "world_position_unavailable") then return nil end
        return nil, problem or {code = "stale_map_generation"}
    end, function(_, marker)
        readiness = nil
        if not current() then return end
        checkpoint = {x = marker.x, y = marker.y, z = marker.z}
        report(("floor recovery anchor xyz=%.2f,%.2f,%.2f generation=%d")
            :format(checkpoint.x, checkpoint.y, checkpoint.z, map.map_generation))
    end, {interval = 0.25, timeout = 12, on_error = function(_, problem)
        readiness = nil
        report("floor recovery anchor " .. tostring(problem and problem.code), "warn")
        close()
    end})
    if not readiness then close(); return nil, issue end
    return {close = close}
end
