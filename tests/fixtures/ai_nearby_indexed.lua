local query = dluma.ai.nearby_indexed
assert(type(query) == "function", "missing indexed AI proximity API")
local mod = dluma.mod()
local mode = dluma.current_project()
local function failed(code, ...)
    local result, err = query(...)
    assert(not result and err and err.code == code, err and err.code)
    return err
end

if mode == "nearby_invalid" then
    for _, radius in ipairs({-1, 0, 201, "20", false, 0/0, math.huge}) do
        failed("invalid_argument", radius, "HumanAI", 3)
    end
    for _, cls in ipairs({"Biter", "humanai", "HumanAI" .. string.char(0), 10}) do
        failed("invalid_argument", 20, cls, 3)
    end
    for _, limit in ipairs({0, 17, 2.5, "2", false}) do
        failed("invalid_argument", 20, nil, limit)
    end
    failed("invalid_argument", 20, "AI", 3, true)
elseif mode == "nearby_no_world_permission" then
    assert(failed("permission_denied", 20, "HumanAI", 3).permission == "world.query")
elseif mode == "nearby_no_player_permission" then
    assert(failed("permission_denied", 20, "HumanAI", 3).permission == "player.read")
elseif mode == "nearby_global" then
    failed("scope_denied", 20, "HumanAI", 3)
elseif mode == "nearby_editor" or mode == "nearby_old_host" then
    failed("unsupported_capability", 20, "HumanAI", 3)
elseif mode == "nearby_no_map" then
    assert(failed("not_ready", 20, "HumanAI", 3).retryable)
elseif mode == "nearby_player_pending" then
    assert(failed("player_position_unavailable", 20, "HumanAI", 3).retryable)
elseif mode == "nearby_budget" then
    assert(not failed("ai_index_query_limit", 20, "HumanAI", 3).retryable)
elseif mode == "nearby_stale" then
    assert(failed("stale_map_generation", 20, "HumanAI", 3).retryable)
elseif mode:match("^nearby_bad_") then
    failed("invalid_host_result", 20, "HumanAI", 3)
elseif mode == "nearby_empty" then
    local result, err = query(20, "HumanAI", 3)
    assert(result and not err and result.map_generation == 17 and #result.items == 0)
elseif mode == "nearby_defaults" then
    assert(#assert(query(200)).items == 0)
    assert(#assert(query(10, "AI", 1)).items == 0)
else
    local result, err = query(20, "HumanAI", 3)
    assert(result and not err, err and err.code)
    assert(result.map_generation == 17 and #result.items == 2)
    local a, b = result.items[1], result.items[2]
    assert(a.id == 10 and a.distance == 5 and a.position.x == 3 and a.position.y == 4)
    assert(b.id == 11 and b.distance == 5 and b.position.x == -3)
    assert(a.name == b.name and a.class_name == "HumanAI" and a.entity == nil)
    assert(not pcall(function() a.name = "changed" end))
    assert(not pcall(function() b.position.x = 99 end))
    if mode == "nearby_reload" then
        mod:on_map_unload(function()
            failed("not_ready", 20, "HumanAI", 3)
        end)
        mod:on_map_load(function()
            local current = assert(query(20, "HumanAI", 3))
            assert(current.map_generation == 18 and result.map_generation == 17)
            dluma.log("info", "nearby-reload-ok")
        end)
    end
end
return mod
