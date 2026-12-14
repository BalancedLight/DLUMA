-- Use real host-created userdata. No script-defined handles or fake Lua readers.
local mod = dluma.mod()
local mode = dluma.current_project()
assert(type(dluma.ai) == "table" and type(dluma.ai.inspect) == "function", "AI inspection API missing")
local inspect = dluma.ai.inspect
local function rejected(code, retryable, value, err)
    assert(value == nil and err and err.code == code, tostring(err and err.code))
    assert(err.retryable == retryable)
end
local function check_actor(actor, name, class, id, generation)
    assert(actor.tracked == true and actor.name == name and actor.class_name == class)
    assert(actor.id == id and actor.map_generation == generation)
    assert(actor.alive == nil and actor.health == nil and actor.archetype == nil)
    assert(not pcall(function() actor.name = "changed" end))
end
local failure = {
    inspect_invalid = {"invalid_argument", false},
    inspect_denied = {"permission_denied", false},
    inspect_wrong_class = {"wrong_object_class", false},
    inspect_lost = {"ai_entity_not_tracked", true},
    inspect_unknown = {"ai_entity_not_tracked", false},
    inspect_foreign_snapshot = {"invalid_host_snapshot", false},
    inspect_changed_name = {"invalid_host_snapshot", false},
    inspect_changed_class = {"invalid_host_snapshot", false},
    inspect_bad_size = {"invalid_host_snapshot", false},
    inspect_negative_id = {"invalid_host_snapshot", false},
    inspect_bad_stamp = {"invalid_host_snapshot", false},
    inspect_changed_id = {"invalid_host_snapshot", false},
    inspect_no_host = {"host_adapter_unavailable", false},
    inspect_host_stale = {"stale_map_generation", false},
}
if mode == "inspect_reload" or mode == "inspect_same_generation" then
    local original = assert(dluma.world.find("near"))
    local first = assert(inspect(original))
    check_actor(first, "near", "HumanAI", 1, 17)
    mod:on_map_unload(function()
        rejected("stale_map_generation", false, inspect(original))
    end)
    mod:on_map_load(function(ctx)
        rejected("stale_map_generation", false, inspect(original))
        check_actor(assert(inspect(assert(dluma.world.find("near")))), "near", "HumanAI", 1, ctx.map_generation)
        dluma.log("info", "inspect-reload-ok")
    end)
elseif mode == "inspect_invalid" or mode == "inspect_denied" then
    rejected(failure[mode][1], failure[mode][2], inspect(12))
    rejected(failure[mode][1], failure[mode][2], inspect({entity=12}))
else
    local name = mode == "inspect_wrong_class" and "decoy" or "near"
    local entity = assert(dluma.world.find(name))
    if mode == "inspect_changed_id" then assert(entity:is_valid()) end
    if failure[mode] then
        rejected(failure[mode][1], failure[mode][2], inspect(entity))
    else
        assert(entity.id == 0, "runtime world.find should leave native ID unfilled")
        local cls = mode == "inspect_ai_class" and "AI" or "HumanAI"
        check_actor(assert(inspect(entity)), name, cls, mode == "inspect_zero" and 0 or 1, 17)
        assert(entity.id == 0, "inspection must not replace or mutate the handle")
    end
end
return mod
