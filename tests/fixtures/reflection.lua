local mod = dluma.mod()
local r = assert(dluma.reflection)
assert(r.version == 1 and r.capability_id == 13)
assert(r.read == nil and r.set == nil and r.invoke == nil and r.list == nil)
assert(not pcall(function() r.class_of = false end))
local function fails(code, result, err)
    assert(result == nil and err and err.code == code, tostring(err and err.code))
end
local mode = dluma.current_project()
if mode == 'denied' then
    fails('permission_denied', r.class_of({}))
    return mod
end
local actor = assert(dluma.world.find("Actor"))
if mode ~= 'ok' and mode ~= 'same_generation' then
    fails(mode, r.class_of(actor))
    return mod
end
local point = assert(dluma.world.find("Start"))
assert(dluma.capability(13).ready)
assert(r.class_of(actor) == "HumanAI" and r.class_of(point) == "SpawnPoint")
assert(r.is_a(actor, "AI") and r.is_a(actor, "IGSObject"))
local negative, err = r.is_a(point, "AI")
assert(negative == false and err == nil)
assert(r.field_type(actor, "m_CrowdSpawnPlaceId") == "ushort")
assert(r.field_type(point, "m_LEnableState") == "bool")
fails("not_found", r.field_type(point, "m_CrowdSpawnPlaceId"))
fails("not_found", r.is_a(actor, "UnknownClass"))
fails("not_found", r.field_type(actor, "UnknownField"))
fails("invalid_argument", r.class_of({}))
fails("invalid_argument", r.is_a(actor, ""))
fails("invalid_argument", r.field_type(actor, "x\0y"))
fails("invalid_argument", r.class_of(actor, 1))
fails("invalid_argument", r.is_a(actor, string.rep("a", 96)))
mod:on_map_unload(function()
    fails("stale_handle", r.class_of(actor))
end)
mod:on_map_load(function()
    fails("stale_handle", r.is_a(actor, "AI"))
    fails("stale_handle", r.field_type(actor, "m_CrowdSpawnPlaceId"))
    assert(r.class_of(assert(dluma.world.find("Actor"))) == "HumanAI")
    dluma.log("info", "verified reload")
end)
return mod
