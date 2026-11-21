local mod = dluma.mod()
local function log(s) dluma.log("APPEARANCE_PROBE " .. s) end

-- Bounded output makes unfamiliar response fields visible without assuming success.
local function dump(label, value, depth)
    if type(value) ~= "table" then
        log(label .. "=" .. tostring(value))
        return
    end
    if depth >= 3 then log(label .. "=<table>"); return end
    local count = 0
    for key, item in pairs(value) do
        count = count + 1
        if count > 128 then log(label .. "=<truncated>"); break end
        dump(label .. "." .. tostring(key), item, depth + 1)
    end
    if count == 0 then log(label .. "={}") end
end

local function call(name, argument)
    if not dluma.player or type(dluma.player[name]) ~= "function" then
        log(name .. " unavailable: API is absent in this build")
        return nil
    end
    local ran, value, err = pcall(dluma.player[name], argument)
    if not ran then log(name .. " failed: " .. tostring(value)); return nil end
    if value == nil or value == false then
        log(name .. " rejected or unavailable")
        dump(name .. ".error", err, 0)
        return nil
    end
    dump(name .. ".result", value, 0)
    if err ~= nil then dump(name .. ".error", err, 0) end
    return value
end

assert(mod:handle("inspect", function(_, event)
    local args = event.arguments or {}
    local offset = args.offset or 0
    if type(offset) ~= "number" or offset < 0 or offset ~= math.floor(offset) then
        log("inspect rejected: offset must be a non-negative integer"); return
    end
    local request = {offset = offset, include_unavailable = true}
    if args.revision ~= nil then request.revision = args.revision end
    call("list_appearances", request)
    call("get_appearance")
end))

assert(mod:handle("verify-selection", function(_, event)
    local args = event.arguments or {}
    local label, expected = args.label, args.expected_name
    if type(label) ~= "string" or #label > 48 or not label:match("^[%w_-]+$") or
       type(expected) ~= "string" or expected == "" then
        log("selection check rejected: expected a short label and outfit name")
        return
    end
    local state = call("get_appearance")
    local passed = state and state.character == "PlayerMan1" and
        state.selected_name == expected and state.resolved_name == expected and
        state.pending == false
    log("selection_check label=" .. label .. " generation=" .. tostring(event.map_generation) ..
        " matched=" .. tostring(not not passed))
end))

local function request(name, event)
    local args = event.arguments or {}
    local count = args.repeat_count or 1
    if type(count) ~= "number" or count ~= math.floor(count) or count < 1 or count > 3 then
        log("request rejected: repeat_count must be an integer from 1 to 3"); return
    end
    for i = 1, count do
        log("request " .. i .. "/" .. count .. " character=PlayerMan1 name=" .. name)
        if not call("set_appearance", {character = "PlayerMan1", name = name}) then break end
    end
    call("get_appearance")
end
assert(mod:handle("training", function(_, event) request("Training", event) end))
assert(mod:handle("mesmer", function(_, event) request("mesmer_normal", event) end))
log("loaded; no appearance request has been made")
return mod
