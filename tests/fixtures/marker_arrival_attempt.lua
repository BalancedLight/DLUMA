-- Compiled position/marker and game-timer routes; no Lua APIs replaced here.
local mod = dluma.mod()
local mode = dluma.current_project()
local await = dluma.std.await_marker_arrival
assert(type(await) == "function", "missing bounded marker arrival API")
local request, result, generation
local cancelled = false
local expected = {
    arrival_success = "arrived", arrival_deadline = "arrived", arrival_same_tick = "arrived",
    arrival_callback_error = "arrived", arrival_reload = "arrived", arrival_same_generation = "arrived",
    arrival_timeout = "timed_out", arrival_unavailable = "unavailable", arrival_failed = "failed"
}
local rejected = {
    arrival_inside = {"already_at_destination", false},
    arrival_invalid = {"invalid_marker_arrival", false},
    arrival_initial_missing = {"marker_not_found", true},
    arrival_quota = {"timer_limit", false},
    arrival_game_denied = {"permission_denied", false},
}
mod:on_map_load(function(ctx)
    if request then assert(not request:cancel(), "outgoing request survived reload") end
    generation = ctx.map_generation
    local settings = {
        name = "ArrivalFlat", expected_class = "ModelObject", radius = 2, vertical_tolerance = 1,
        interval = mode == "arrival_success" and 0.1 or 0.2,
        timeout = mode == "arrival_success" and 0.4 or (mode == "arrival_same_tick" and 0.2 or 0.3),
        on_done = function(final_ctx, outcome)
            assert(not result and expected[mode], "unexpected or repeated completion")
            assert(outcome.status == expected[mode] and outcome.name == "ArrivalFlat")
            assert(outcome.map_generation == generation and final_ctx.map_generation == generation)
            assert(outcome.same_floor == (outcome.status == "arrived" and true or nil))
            if mode == "arrival_unavailable" then
                assert(outcome.error.code == "marker_not_found" and outcome.error.retryable)
            elseif mode == "arrival_failed" then
                assert(outcome.error.code == "wrong_object_class" and not outcome.error.retryable)
            else
                assert(outcome.error == nil)
            end
            assert(not request:cancel(), "completion must already retire its timers")
            result = outcome
            dluma.log("info", "arrival-result:" .. outcome.status)
            if mode == "arrival_callback_error" then error("expected callback failure") end
        end,
    }
    if mode == "arrival_invalid" then settings.timeout = 0 end
    local err
    request, err = await(settings)
    if rejected[mode] then
        assert(not request and err and err.code == rejected[mode][1], err and err.code)
        assert(err.retryable == rejected[mode][2])
        if mode == "arrival_quota" then
            -- If the first reservation leaked, this one-slot script could not schedule.
            local id = assert(dluma.timer.after_game(1, function() error("must be cancelled") end))
            assert(dluma.timer.cancel(id))
        end
    else
        assert(request and not err, err and err.code)
        -- Callers may reuse their settings table after the attempt is armed.
        settings.name = "Missing"
        settings.on_done = function() error("must use captured fields") end
    end
end)
mod:on_key("119", function()
    if mode == "arrival_cancelled" and not cancelled then
        assert(request:cancel() and not request:cancel())
        cancelled = true
    end
    assert((result and result.status) == expected[mode])
    dluma.log("info", "arrival-fixture-ok")
end)
return mod
