-- Exercise the example helper with copied values and an in-memory host.
local start = assert(loadfile("examples/magic-story-trial/floor_recovery.lua"))()

local function fixture()
    local ctx = {map = "dluma_api_lab", project = "fixture", map_generation = 7}
    local state = {
        current = true,
        award = true,
        marker = {x = 0, y = 5, z = 0, map_generation = 7},
        position = {x = 0, y = 3, z = 0, map_generation = 7},
        vitals = {alive = true, health = 100, max_health = 100, map_generation = 7},
        requests = 0,
        refused = false,
        timers = {},
        reports = {},
    }
    local function copy(value)
        if not value then return nil end
        local result = {}
        for key, item in pairs(value) do result[key] = item end
        return result
    end
    dluma = {
        map = {is_current = function(value)
            return state.current and (value == ctx or value == ctx.map_generation)
        end},
        world = {marker_position = function(name, class)
            assert(name == "MapStart" and class == "SpawnPoint")
            if not state.marker then return nil, {code = "not_ready", retryable = true} end
            return copy(state.marker)
        end},
        player = {
            position = function()
                if not state.position then return nil, {code = "not_ready", retryable = true} end
                return copy(state.position)
            end,
            vitals = function()
                if not state.vitals then return nil, {code = "not_ready", retryable = true} end
                return copy(state.vitals)
            end,
        },
        std = {}, timer = {},
    }
    function dluma.std.wait_ready(current, probe, ready, options)
        assert(current == ctx and type(probe) == "function" and type(ready) == "function")
        state.readiness = {probe = probe, ready = ready, options = options, cancelled = false}
        return {cancel = function(self)
            state.readiness.cancelled = true
            return true
        end}
    end
    function dluma.std.watch_player_alive(options)
        assert(type(options) == "table" and type(options.on_change) == "function")
        state.watch = options
        return {cancel = function(self) state.watch_cancelled = true; return true end}
    end
    function dluma.timer.after_game(delay, callback)
        assert(delay == 0.25 and type(callback) == "function")
        local token = #state.timers + 1
        state.timers[token] = {callback = callback}
        return token
    end
    function dluma.timer.cancel(token)
        local item = state.timers[token]
        if not item or item.cancelled or item.fired then return false end
        item.cancelled = true
        state.cancellations = (state.cancellations or 0) + 1
        return true
    end
    local handle, problem = start(ctx, function() return state.award end, function()
        state.requests = state.requests + 1
        if state.refused then return nil, {code = "fixture_refused"} end
        return true
    end, function(...) state.reports[#state.reports + 1] = {...} end)
    assert(handle and not problem)
    local function ready()
        local request = assert(state.readiness)
        assert(not request.cancelled)
        local result, err = request.probe(ctx)
        if result then request.ready(ctx, result) end
        return result, err
    end
    local function edge(alive, previous, generation, health)
        state.watch.on_change({alive = alive, health = health or (alive and 100 or 0),
            max_health = 100, map_generation = generation or 7}, previous)
    end
    local function pending()
        local count = 0
        for _, item in ipairs(state.timers) do
            if not item.fired and not item.cancelled then count = count + 1 end
        end
        return count
    end
    local function flush()
        for _, item in ipairs(state.timers) do
            if not item.fired and not item.cancelled then
                item.fired = true
                item.callback()
                return true
            end
        end
        return false
    end
    return state, handle, ready, edge, pending, flush
end

-- Neither an absent checkpoint nor an unobserved death is enough to act.
do
    local state, handle, ready, edge, pending, flush = fixture()
    state.marker = nil
    assert(not ready())
    edge(false, true); edge(true, false)
    assert(pending() == 0 and state.requests == 0)
    state.marker = {x = 0, y = 5, z = 0, map_generation = 7}
    assert(ready())
    edge(true, false)
    assert(pending() == 0 and state.requests == 0)
    handle.close()
end

-- A learned award, observed death, same generation, vertical and horizontal
-- position are all required at the alive edge.
do
    local state, handle, ready, edge, pending = fixture()
    assert(ready())
    state.award = false
    edge(false, true); edge(true, false)
    assert(pending() == 0)
    state.award = true
    edge(true, false)
    assert(pending() == 0)
    state.position.y = 4.1
    edge(false, true); edge(true, false)
    assert(pending() == 0)
    state.position.y, state.position.x = 3, 1.01
    edge(false, true); edge(true, false)
    assert(pending() == 0)
    state.position.x = 0
    edge(false, true, 7, 80); edge(true, false)
    assert(pending() == 0 and state.requests == 0)
    edge(false, true, 6); edge(true, false, 6)
    assert(pending() == 0 and state.requests == 0)
    handle.close()
end

-- A change in the checkpoint, map, position, or alive state before the
-- deferred check withholds the request and requires a new life cycle.
for _, change in ipairs({"marker", "missing_marker", "position", "vitals", "missing_vitals", "map", "stale", "above", "outside", "award"}) do
    local state, handle, ready, edge, pending, flush = fixture()
    assert(ready())
    edge(false, true); edge(true, false)
    assert(pending() == 1 and state.requests == 0)
    if change == "marker" then state.marker.x = 2
    elseif change == "missing_marker" then state.marker = nil
    elseif change == "position" then state.position = nil
    elseif change == "vitals" then state.vitals.alive = false
    elseif change == "missing_vitals" then state.vitals = nil
    elseif change == "map" then state.current = false
    elseif change == "above" then state.position.y = 4.01
    elseif change == "outside" then state.position.z = 1.01
    elseif change == "award" then state.award = false
    else state.position.map_generation = 6 end
    assert(flush() and state.requests == 0)
    edge(true, false)
    assert(pending() == 0 and state.requests == 0)
    handle.close()
end

-- The exact horizontal and vertical limits are inclusive.
do
    local state, handle, ready, edge, pending, flush = fixture()
    assert(ready())
    state.position.x, state.position.y = 1, 4
    edge(false, true); edge(true, false)
    assert(pending() == 1 and flush() and state.requests == 1)
    handle.close()
end

-- A new death cancels a pending check, and only a new alive edge may retry.
do
    local state, handle, ready, edge, pending, flush = fixture()
    assert(ready())
    edge(false, true); edge(true, false); edge(true, false)
    assert(pending() == 1 and state.requests == 0)
    edge(false, true)
    assert(pending() == 0 and state.cancellations == 1 and not flush())
    edge(true, false)
    assert(pending() == 1 and flush() and state.requests == 1)
    handle.close()
end

-- A refusal is not retried in the same life. A second genuine life cycle can
-- make a fresh request, and duplicate alive callbacks do not add attempts.
do
    local state, handle, ready, edge, pending, flush = fixture()
    assert(ready())
    state.refused = true
    edge(false, true); edge(true, false)
    assert(pending() == 1 and flush() and state.requests == 1)
    edge(true, false); edge(true, true)
    assert(pending() == 0 and state.requests == 1)
    state.refused = false
    edge(false, true); edge(true, false); edge(true, false)
    assert(pending() == 1 and flush() and state.requests == 2)
    edge(true, false)
    assert(state.requests == 2)
    handle.close()
end

-- Closing with an outstanding check cancels it and the observer.
do
    local state, handle, ready, edge, pending, flush = fixture()
    assert(ready())
    edge(false, true); edge(true, false)
    assert(pending() == 1)
    handle.close()
    assert(state.watch_cancelled and pending() == 0 and not flush())
    assert(state.requests == 0)
end

print("PASS magic floor recovery")
