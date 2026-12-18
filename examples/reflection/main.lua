-- Declare world.query in mod.dluma.json. Replace Actor with a unique object name.
local mod = dluma.mod()
local r = dluma.reflection
if not r or r.version ~= 1 then return mod end

local function describe()
    local capability = dluma.capability(r.capability_id)
    if not capability or not capability.ready then return end
    local actor, problem = dluma.world.find("Actor")
    if not actor then return nil, problem end
    local class, err = r.class_of(actor)
    if not class then return nil, err end
    local ai, reason = r.is_a(actor, "AI")
    if ai == nil then return nil, reason end
    if not ai then return class end
    local kind, failure = r.field_type(actor, "m_CrowdSpawnPlaceId")
    if not kind then return nil, failure end
    return class .. " / m_CrowdSpawnPlaceId (" .. kind .. ")"
end

local attempts = 0
mod:on_map_load(function() attempts = 0 end)
mod:on_update(function()
    if attempts >= 120 then return end
    attempts = attempts + 1
    local description, error = describe()
    if description then
        dluma.log("info", description)
        attempts = 120
    elseif error and not error.retryable then
        dluma.log("warn", error.code)
        attempts = 120
    end
end)
return mod
