local mod = dluma.mod()
local mode = dluma.current_project()
local nearest = dluma.std.nearest_indexed_ai
assert(type(nearest) == "function", "missing indexed AI handle helper")

local function fail(code, retry, value, err)
    assert(value == nil and err and err.code == code, tostring(err and err.code))
    assert(err.retryable == retry)
end

local failures = {
    nearest_invalid = {"invalid_argument",false},
    nearest_pending = {"world_index_not_ready",true},
    nearest_unsupported = {"unsupported_capability",false},
    nearest_no_map = {"not_ready",true},
    nearest_denied = {"permission_denied",false},
    nearest_ambiguous = {"host_error",false},
    nearest_disappeared = {"not_found",false},
    nearest_lost = {"ai_entity_not_tracked",true},
    nearest_reused_id = {"indexed_ai_identity_changed",true},
    nearest_replacement_class = {"indexed_ai_identity_changed",true},
    nearest_replacement_name = {"invalid_host_snapshot",false},
    nearest_foreign_snapshot = {"invalid_host_snapshot",false}
}

if mode == "nearest_empty" then
    local hit, err = nearest(20, "HumanAI")
    assert(hit == nil and err == nil)
elseif failures[mode] then
    local err = failures[mode]
    fail(err[1],err[2],nearest(mode == "nearest_invalid" and 0 or 20,"HumanAI"))
else
    local filter = "HumanAI"
    if mode == "nearest_ai" then filter = "AI"
    elseif mode == "nearest_unfiltered" then filter = nil end
    local hit = assert(nearest(20, filter))
    assert(type(hit.entity) == "userdata" and hit.entity.name == "near")
    assert(hit.entity.id == 0, "world.find does not expose the mapped engine object ID")
    assert(hit.name == "near" and hit.id == 1 and hit.class_name == (filter or "HumanAI"))
    assert(hit.distance == 5 and hit.position.x == 3 and hit.position.y == 4 and hit.map_generation == 17)
    assert(hit.alive == nil and hit.health == nil)
    if mode == "nearest_reload" then
        mod:on_map_unload(function()
            fail("not_ready",true,nearest(20,"HumanAI"))
        end)
        mod:on_map_load(function()
            fail("stale_map_generation",false,dluma.ai.inspect(hit.entity))
            local current = assert(nearest(20,"HumanAI"))
            assert(current.map_generation == 18 and hit.map_generation == 17)
            assert(current.entity ~= hit.entity)
            dluma.log("info","nearest-reload-ok")
        end)
    end
end
return mod
