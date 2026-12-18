-- Project-scoped Lab example. Event handlers must deduplicate their stable IDs.
local tree = {id="lab:magic-story",label="Magic",skills={
    {id="spark",label="Spark",icon="ApiLabXP/MagicSpark"},
    {id="ward",label="Ward",icon="/screen/ApiLabMagicPage/WardIcon",requires={"spark"},
        max_rank=2,action="lab:magic-story-ward"}
}}
local costs = {100, 100}
local checkpoint = "magic-story-v1"

local function problem(code)
    return nil, {code=code}
end

local function call_once(callback, ...)
    -- Callbacks cannot suspend a transaction or retain its busy guard.
    local thread = coroutine.create(callback)
    local ok, result = coroutine.resume(thread, ...)
    local complete = coroutine.status(thread) == "dead"
    if not complete then coroutine.close(thread) end
    return ok and complete and result == true
end

return function(std, slot, options)
    if type(std) ~= "table" or type(slot) ~= "string" or type(options) ~= "table"
        or type(options.on_reveal) ~= "function" or type(options.on_ward_gate) ~= "function"
        or (options.can_request_ward ~= nil and type(options.can_request_ward) ~= "function")
        or (options.on_change ~= nil and type(options.on_change) ~= "function") then
        return problem("magic_story_invalid_options")
    end
    local on_reveal, on_ward_gate = options.on_reveal, options.on_ward_gate
    local can_request_ward = options.can_request_ward
    local on_change = options.on_change
    local busy, closed, revision = false, false, 0
    local ward_delivery = {}
    local registry, handle, reveal, gate, expected

    local function new_handle(payload)
        local r = std.new_skill_registry()
        local settings = payload and {saved=payload} or {ranks={spark=1},points=0}
        local h, why = r.register(tree, costs, settings)
        if not h then r.close(); return nil, why end
        local bound, bind_error = h.bind_action("lab:magic-story-ward", function() return true end)
        if not bound then r.close(); return nil, bind_error end
        return {registry=r,handle=h}
    end

    local function encode(h, next_reveal, next_gate)
        local payload, why = h.save()
        if not payload then return nil, why end
        return ("MST1\n%d%d\n%s"):format(next_reveal,next_gate,payload)
    end

    local function validate_state(h, saved_reveal, saved_gate)
        local state = h.snapshot()
        local level, xp = state.progression.level, state.progression.xp
        local ward, points = state.skills.ranks.ward, state.skills.points
        if state.skills.ranks.spark ~= 1 then return false end
        if saved_gate > 0 and saved_reveal ~= 2 then return false end
        if saved_reveal == 0 then
            return saved_gate == 0 and level == 1 and xp == 0 and points == 0 and ward == nil
        end
        if xp ~= 25 then return false end
        if level == 3 then
            return saved_gate == 2 and (ward == 1 and points == 1 or ward == 2 and points == 0)
        end
        if level ~= 2 then return false end
        if saved_gate == 0 then return points == 1 and ward == nil end
        return points == 0 and ward == 1
    end

    local function decode(data)
        if type(data) ~= "string" then return problem("magic_story_invalid_save") end
        local a, b, payload = data:match("^MST1\n([012])([012])\n(.+)$")
        if not a then return problem("magic_story_invalid_save") end
        local saved_reveal, saved_gate = tonumber(a), tonumber(b)
        local loaded, why = new_handle(payload)
        if not loaded then return nil, why end
        if not validate_state(loaded.handle, saved_reveal, saved_gate) then
            loaded.registry.close()
            return problem("magic_story_invalid_save")
        end
        loaded.reveal, loaded.gate = saved_reveal, saved_gate
        return loaded
    end

    local record, read_error = std.progress_load(slot)
    if read_error then return nil, read_error end
    if record then
        if record.version ~= 1 or record.checkpoint ~= checkpoint then return problem("magic_story_incompatible") end
        local loaded, why = decode(record.data)
        if not loaded then return nil, why end
        registry, handle, reveal, gate, expected = loaded.registry, loaded.handle,
            loaded.reveal, loaded.gate, record.data
    else
        local loaded, why = new_handle()
        if not loaded then return nil, why end
        registry, handle, reveal, gate = loaded.registry, loaded.handle, 0, 0
    end

    local story = {}
    local function notify_change(kind, previous_revision)
        if on_change and revision ~= previous_revision then
            call_once(on_change, {kind=kind,revision=revision})
        end
    end
    local function available()
        if closed then return problem("magic_story_closed") end
        if busy then return problem("magic_story_busy") end
        return true
    end
    local function check_current()
        local current, read_problem = std.progress_load(slot)
        if read_problem then return nil, read_problem end
        if (expected == nil and current ~= nil) or
            (expected ~= nil and (not current or current.version ~= 1 or
                current.checkpoint ~= checkpoint or current.data ~= expected)) then
            return problem("magic_story_stale")
        end
        return true
    end
    local function persist(h, next_reveal, next_gate)
        if revision >= 9007199254740991 then return problem("magic_story_revision_overflow") end
        local data, why = encode(h,next_reveal,next_gate)
        if not data then return nil, why end
        local current, read_problem = check_current()
        if not current then return nil, read_problem end
        local ok, save_problem = std.progress_save(slot,{version=1,checkpoint=checkpoint,data=data})
        if not ok then return nil, save_problem end
        expected, reveal, gate = data, next_reveal, next_gate
        revision = revision + 1
        return true
    end
    local function deliver(kind)
        local pending = kind == "reveal" and reveal == 1 or kind == "ward" and gate == 1
        if not pending then return true end
        local current, why = check_current()
        if not current then return nil, why end
        local event_id = slot .. ":" .. kind
        local delivered
        if kind == "ward" then delivered = call_once(on_ward_gate, event_id, ward_delivery)
        else delivered = call_once(on_reveal, event_id) end
        if not delivered then return problem("magic_story_delivery_failed") end
        return persist(handle,kind == "reveal" and 2 or reveal,kind == "ward" and 2 or gate)
    end
    local function apply_change(kind)
        local payload, why = handle.save()
        if not payload then return nil, why end
        local candidate
        candidate, why = new_handle(payload)
        if not candidate then return nil, why end
        local result
        if kind == "reveal" then
            result, why = candidate.handle.grant_xp(125)
        elseif kind == "training" then
            result, why = candidate.handle.grant_xp(100)
        else
            result, why = candidate.handle.unlock("ward")
        end
        if not result then candidate.registry.close(); return nil, why end
        local ok
        ok, why = persist(candidate.handle,kind == "reveal" and 1 or reveal,kind == "ward" and 1 or gate)
        if not ok then candidate.registry.close(); return nil, why end
        registry.close()
        registry, handle = candidate.registry, candidate.handle
        return true
    end
    function story.signal()
        local ok, why = available()
        if not ok then return nil, why end
        busy = true
        local previous_revision = revision
        if reveal == 0 then ok, why = apply_change("reveal") end
        if ok then ok, why = deliver("reveal") end
        notify_change("signal", previous_revision)
        busy = false
        return ok, why
    end
    local function check_ward_purchase()
        if reveal ~= 2 then return problem("magic_story_reveal_pending") end
        if gate ~= 0 or not can_request_ward then return true end
        busy = true
        local allowed = call_once(can_request_ward)
        busy = false
        if not allowed then return problem("magic_story_ward_request_unresolved") end
        return true
    end
    function story.unlock_ward()
        local ok, why = available()
        if not ok then return nil, why end
        ok, why = check_ward_purchase()
        if not ok then return nil, why end
        busy = true
        local previous_revision = revision
        if gate == 0 then ok, why = apply_change("ward") end
        if ok then ok, why = deliver("ward") end
        notify_change("unlock", previous_revision)
        busy = false
        return ok, why
    end
    -- Called from the authored acknowledgment after the first wand grant.
    function story.complete_ward_training()
        local ok, why = available()
        if not ok then return nil, why end
        if gate ~= 2 then return problem("magic_story_ward_training_pending") end
        if handle.snapshot().progression.level == 3 then return true end
        busy = true
        local previous_revision = revision
        ok, why = apply_change("training")
        notify_change("training", previous_revision)
        busy = false
        return ok, why
    end
    function story.resume()
        local ok, why = available()
        if not ok then return nil, why end
        busy = true
        local previous_revision = revision
        ok, why = deliver("reveal")
        if ok then ok, why = deliver("ward") end
        notify_change("resume", previous_revision)
        busy = false
        return ok, why
    end
    function story.snapshot()
        if closed then return problem("magic_story_closed") end
        return {skill=handle.snapshot(),reveal=reveal,ward_gate=gate}
    end
    function story.is_revealed()
        return not closed and reveal == 2
    end
    function story.ward_delivery_token(expected_gate)
        if closed or busy or gate == 0 or gate ~= expected_gate then return nil end
        local current, why = check_current()
        if not current then return nil, why end
        return ward_delivery
    end
    function story.retry_provider()
        if closed then return problem("magic_story_closed") end
        return {
            snapshot=function()
                local ok, why = available()
                if not ok then return nil, why end
                ok, why = check_current()
                if not ok then return nil, why end
                local data
                data, why = encode(handle, reveal, gate)
                if not data then return nil, why end
                return {revision=revision, data=data}
            end,
            restore=function(expected_revision, data, receipt)
                local ok, why = available()
                if not ok then return nil, why end
                if type(expected_revision) ~= "number" or expected_revision ~= revision then
                    return problem("magic_story_revision_changed")
                end
                local function identity(value)
                    return type(value) == "string" and #value > 0 and #value <= 128
                        and not value:find("%c")
                end
                if type(receipt) ~= "table" or not identity(receipt.session)
                    or not identity(receipt.checkpoint) or type(receipt.retry_sequence) ~= "number"
                    or receipt.retry_sequence < 1 or receipt.retry_sequence > 9007199254740991
                    or receipt.retry_sequence % 1 ~= 0 then
                    return problem("magic_story_invalid_retry_receipt")
                end
                ok, why = check_current()
                if not ok then return nil, why end
                local candidate
                candidate, why = decode(data)
                if not candidate then return nil, why end
                local canonical
                canonical, why = encode(candidate.handle, candidate.reveal, candidate.gate)
                if not canonical or canonical ~= data then
                    candidate.registry.close()
                    if not canonical then return nil, why end
                    return problem("magic_story_invalid_save")
                end
                busy = true
                local previous_revision = revision
                ok, why = persist(candidate.handle, candidate.reveal, candidate.gate)
                if ok then
                    registry.close()
                    registry, handle = candidate.registry, candidate.handle
                    ward_delivery = {}
                    notify_change("restore", previous_revision)
                else
                    candidate.registry.close()
                end
                busy = false
                return ok, why
            end,
        }
    end
    -- The rank presentation reads the current committed handle, which is
    -- replaced whenever a story transaction succeeds.
    function story.rank_provider()
        if closed then return problem("magic_story_closed") end
        return {
            snapshot=function() return handle.snapshot() end,
            describe_tree=function() return handle.describe_tree() end,
            preview_unlock=function(skill)
                local ok, why = available()
                if not ok then return nil, why end
                if skill ~= "ward" then return problem("magic_story_unknown_skill") end
                ok, why = check_ward_purchase()
                if not ok then return nil, why end
                local plan, problem = handle.preview_unlock(skill)
                if plan then plan.revision = revision end
                return plan, problem
            end,
            unlock=function(skill)
                local ok, why = available()
                if not ok then return nil, why end
                if skill ~= "ward" then return problem("magic_story_unknown_skill") end
                if reveal ~= 2 then return problem("magic_story_reveal_pending") end
                local plan
                plan, why = handle.preview_unlock(skill)
                if not plan then return nil, why end
                if plan.rank == 1 then
                    ok, why = story.unlock_ward()
                else
                    busy = true
                    local previous_revision = revision
                    ok, why = apply_change("upgrade")
                    notify_change("unlock", previous_revision)
                    busy = false
                end
                -- The purchase has already been saved at gate 1. Delivery is
                -- a separate retryable story operation, not a failed purchase.
                if not ok and not (gate == 1 and why and why.code == "magic_story_delivery_failed") then
                    return nil, why
                end
                return plan
            end,
        }
    end
    function story.close()
        if closed then return true end
        local ok, why = available()
        if not ok then return nil, why end
        registry.close(); closed = true
        return true
    end
    return story
end
