-- Persist equipment intent separately from the story's learned ranks.
local checkpoint = "magic-equipment-preference-v1"

local function failure(code)
    return nil, {code = code}
end

return function(std, story_slot, preference_slot, equipment)
    if type(std) ~= "table" or type(std.progress_load) ~= "function"
        or type(std.progress_save) ~= "function" or type(story_slot) ~= "string"
        or type(preference_slot) ~= "string" or story_slot == preference_slot
        or (equipment ~= nil and (type(equipment) ~= "table" or type(equipment.reconcile) ~= "function")) then
        return failure("magic_equipment_preference_invalid_options")
    end

    local busy, pending_retry = false, nil
    local function load()
        local record, problem = std.progress_load(preference_slot)
        if problem then return nil, problem end
        if not record then return true, nil, false end
        if record.version ~= 1 or record.checkpoint ~= checkpoint
            or (record.data ~= "enabled" and record.data ~= "disabled") then
            return failure("magic_equipment_preference_incompatible")
        end
        return record.data == "enabled", nil, true
    end

    local function invoke(operation)
        local called, result, problem = pcall(operation)
        if not called then return failure("magic_equipment_preference_failed") end
        return result, problem
    end
    local function run(operation)
        if busy then return failure("magic_equipment_preference_busy") end
        busy = true
        local result, problem = invoke(operation)
        busy = false
        return result, problem
    end
    local function reconcile_saved(snapshot)
        if not equipment then return failure("unsupported_capability") end
        local wanted, problem = load()
        if problem then return nil, problem end
        return equipment.reconcile(snapshot, wanted)
    end

    local preference = {}
    function preference.get()
        local wanted, problem = load()
        return wanted, problem
    end
    function preference.reconcile(snapshot)
        return run(function() return reconcile_saved(snapshot) end)
    end
    function preference.restore_after_retry(retry, token, story, expected_sequence)
        if type(retry) ~= "table" or type(retry.restore_checkpoint) ~= "function"
            or type(story) ~= "table" or type(story.snapshot) ~= "function" then
            return failure("magic_equipment_preference_invalid_retry")
        end
        return run(function()
            local restored, problem, completed_now = retry.restore_checkpoint(token, expected_sequence)
            if not restored then return nil, problem end
            if completed_now then
                pending_retry = {retry=retry, token=token, story=story, sequence=expected_sequence}
            elseif not pending_retry or pending_retry.retry ~= retry or pending_retry.token ~= token
                or pending_retry.story ~= story or expected_sequence == nil
                or pending_retry.sequence ~= expected_sequence then
                return true
            end

            -- A story listener cannot mutate the slot before Retry finishes
            -- checking it. Apply the saved preference after completion.
            local applied, reconcile_problem = invoke(function()
                local snapshot, snapshot_problem = story.snapshot()
                if not snapshot then return nil, snapshot_problem end
                return reconcile_saved(snapshot)
            end)
            if not applied and not reconcile_problem then
                reconcile_problem = {code = "magic_equipment_preference_failed"}
            end
            if not reconcile_problem then pending_retry = nil end
            return true, reconcile_problem
        end)
    end
    function preference.set(wanted, snapshot)
        if type(wanted) ~= "boolean" then
            return failure("magic_equipment_preference_invalid_intent")
        end
        return run(function()
            local old, problem, exists = load()
            if problem then return nil, problem end
            if not exists or old ~= wanted then
                local saved, save_problem = std.progress_save(preference_slot, {
                    version = 1, checkpoint = checkpoint,
                    data = wanted and "enabled" or "disabled",
                })
                if not saved then
                    return nil, save_problem or {code = "magic_equipment_preference_write_failed"}
                end
            end
            if equipment then return equipment.reconcile(snapshot, wanted) end
            return true
        end)
    end
    return preference
end
