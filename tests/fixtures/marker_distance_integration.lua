-- Drive the public stdlib; never replace the registered Lua APIs or map sampler.
local mod = dluma.mod()
local mode = dluma.current_project()
local nearest = dluma.std.nearest_named_marker
local within = dluma.std.player_within_marker
local class = "ModelObject"

local function problem(code, retryable, value, err)
    assert(value == nil and err and err.code == code, tostring(err and err.code))
    assert(err.retryable == retryable)
end

local function check_winner(result, name, distance, generation)
    assert(result and result.name == name and result.distance == distance)
    assert(result.map_generation == generation)
    assert(dluma.map.is_current(result.map_generation) == true)
end

if mode == "distance" then
    local result = assert(nearest({"ArrivalNear"}, class))
    check_winner(result, "ArrivalNear", 13, 17)
    assert(result.player_position.x == 0 and result.player_position.y == 0 and result.player_position.z == 0)
    assert(result.marker_position.x == 3 and result.marker_position.y == 4 and result.marker_position.z == 12)
elseif mode == "nearest" then
    check_winner(assert(nearest({"Missing", "ArrivalFar", "ArrivalNear"}, class)), "ArrivalNear", 13, 17)
elseif mode == "tie" then
    check_winner(assert(nearest({"ArrivalTwin", "ArrivalNear"}, class)), "ArrivalTwin", 13, 17)
elseif mode == "empty" then
    local result, err = nearest({"Missing"}, class)
    assert(result == nil and err == nil)
elseif mode == "ambiguity" then
    problem("ambiguous", false, nearest({"ArrivalNear", "ArrivalFar"}, class))
elseif mode == "player_wait" then
    problem("player_position_unavailable", true, nearest({"ArrivalNear"}, class))
elseif mode == "index_wait" then
    problem("world_index_not_ready", true, nearest({"ArrivalNear"}, class))
elseif mode == "stale" then
    problem("stale_map_generation", true, nearest({"ArrivalNear"}, class))
elseif mode == "no_map" then
    problem("not_ready", true, nearest({"ArrivalNear"}, class))
elseif mode == "denied_world" or mode == "denied_player" then
    problem("permission_denied", false, nearest({"ArrivalNear"}, class))
elseif mode == "floor" then
    -- Horizontal distance = 5, vertical difference = 4.
    assert(within("ArrivalFloor", 5, 4, class) == true)
    assert(within("ArrivalFloor", 5, 3.9, class) == false)
    assert(within("ArrivalFloor", 4.9, 4, class) == false)
elseif mode == "proximity_missing" then
    problem("marker_not_found", true, within("Missing", 5, 4, class))
elseif mode == "reload" then
    local first
    mod:on_map_load(function()
        local result = assert(nearest({"ArrivalNear"}, class))
        if first then
            assert(not dluma.map.is_current(first.map_generation))
            check_winner(result, "ArrivalNear", 12, 18)
        else
            check_winner(result, "ArrivalNear", 13, 17)
            first = result
        end
    end)
    mod:on_map_unload(function() problem("not_ready", true, nearest({"ArrivalNear"}, class)) end)
elseif mode == "watch" then
    local watch
    mod:on_map_load(function()
        watch = assert(dluma.std.watch_marker_range {
            name = "ArrivalFlat", expected_class = class, interval = 0.1,
            enter_radius = 2, exit_radius = 4,
            enter_vertical_tolerance = 1, exit_vertical_tolerance = 2,
            on_enter = function(_, name)
                assert(name == "ArrivalFlat")
                dluma.log("info", "edge:enter")
            end,
            on_exit = function(_, name)
                assert(name == "ArrivalFlat")
                dluma.log("info", "edge:exit")
            end,
            on_error = function(_, err) dluma.log("error", "unexpected arrival error: "..err.code) end,
        })
    end)
    mod:on_map_unload(function() watch:cancel(); watch = nil end)
else
    error("unknown regression mode: "..mode)
end
return mod
