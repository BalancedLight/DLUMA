local mod = dluma.mod()
local progress = dluma.std
local schema_version = 1
local ordered_checkpoints = {"arrival", "after_bridge", "courtyard"}
local valid_checkpoints = {}
for _, checkpoint in ipairs(ordered_checkpoints) do valid_checkpoints[checkpoint] = true end
local valid_routes = {left = true, right = true}
local applied

local function log(message, level)
    dluma.log(level or "info", "checkpoint sample: " .. message)
end

local function show_state()
    if not applied then
        log("applied=none")
    else
        log(("applied=%s/%s"):format(applied.checkpoint, applied.route))
    end
end

local function clear_state()
    applied = nil
end
mod:on_map_load(clear_state)
mod:on_map_unload(clear_state)

assert(mod:handle("record", function(_, event)
    local args = event.arguments
    if not valid_checkpoints[args.checkpoint] or not valid_routes[args.route] then
        log("record refused: invalid checkpoint or route", "warn")
        return
    end
    local ok, err = progress.progress_save(args.slot, {
        version = schema_version,
        checkpoint = args.checkpoint,
        data = args.route,
    })
    if not ok then
        log("record refused: " .. err.code, "warn")
    else
        log(("recorded %s at %s"):format(args.slot, args.checkpoint))
    end
end))

assert(mod:handle("suggest", function()
    local choice, err = progress.progress_resume_choice(schema_version, ordered_checkpoints)
    if err then
        log("suggest refused: " .. err.code, "warn")
    elseif not choice then
        log("suggestion=none")
    else
        -- A menu may preselect this ID. No restore runs from a suggestion.
        log(("suggestion=%s at %s"):format(choice.id, choice.checkpoint))
    end
end))

assert(mod:handle("restore", function(_, event)
    -- Only restore the expressly selected slot. Never fall back to a suggestion.
    local saved, err = progress.progress_load(event.arguments.slot)
    if err then
        log("restore refused: " .. err.code, "warn")
    elseif not saved then
        log("restore refused: slot is empty", "warn")
    elseif saved.version ~= schema_version or not valid_checkpoints[saved.checkpoint]
        or not valid_routes[saved.data] then
        log("restore refused: incompatible checkpoint record", "warn")
    else
        -- The author owns this step. The sample only changes its own Lua state.
        applied = {checkpoint = saved.checkpoint, route = saved.data}
        show_state()
    end
end))

assert(mod:handle("state", show_state))
return mod
