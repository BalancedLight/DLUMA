-- Exercise the actual project entrypoint and production progress helpers.
-- The quest queue and scalar storage are in-memory test doubles.
local staged = arg and arg[1]
local package_dir = staged or "examples/magic-story-trial"
local main_path = package_dir .. "/main.lua"
local story_path = staged and staged .. "/magic_story.lua" or "examples/api-lab/magic_story.lua"
local preference_path = package_dir .. "/equipment_preference.lua"
local quest = "Quest_DlumaMagicSession1"

local function setup()
    local scalar, callbacks, calls = {}, {keys = {}, handlers = {}}, {}
    local state = {fail_write = false, refuse_award = false, scheduled = 0, cancelled = 0}
    local timers = {}
    local map = {map = "dluma_api_lab", project = "fixture-project", map_generation = 7}
    dluma = {
        hud = {},
        _source_fingerprint = function() return 7 end,
        script_scope = function() return "project" end,
        current_project = function() return "fixture-project" end,
        storage = {},
        map = {current = function() return map end,
            is_current = function(value) return value == map or value == map.map_generation end},
        quests = {},
        timer = {},
        log = function() end,
    }
    function dluma.storage.get(key) return scalar[key] end
    function dluma.storage.set(key, value)
        if state.fail_write then
            state.fail_write = false
            return nil, {code = "fixture_storage_failed"}
        end
        scalar[key] = value
        return true
    end
    function dluma.timer.after_game(delay, callback)
        assert(delay == 0.25 and type(callback) == "function")
        state.scheduled = state.scheduled + 1
        local token = state.scheduled
        timers[#timers + 1] = {token = token, callback = callback}
        return token
    end
    function dluma.timer.cancel(token)
        for _, item in ipairs(timers) do
            if item.token == token and not item.cancelled and not item.fired then
                item.cancelled = true
                state.cancelled = state.cancelled + 1
                return true
            end
        end
        return false
    end
    local api = assert(loadfile("src/dlw_lua54_stdlib.lua"))()
    dluma.std, dluma.xui = api.std, api.xui
    function dluma.quests.advance_to_phase(quest_id, phase_id)
        assert(quest_id == quest)
        if phase_id == "GrantTrialWand" then
            local record = assert(dluma.std.progress_load("magic-story-primary"))
            assert(record.data:sub(1, 8) == "MST1\n22\n", "award queued before Ward acknowledgement persisted")
        end
        calls[#calls + 1] = phase_id
        if phase_id == "GrantTrialWand" and state.refuse_award then
            state.refuse_award = false
            return nil, {code = "fixture_queue_refused"}
        end
        return true
    end
    package.loaded.magic_story = nil
    package.loaded.trial = nil
    package.loaded.equipment_preference = nil
    package.loaded.skills_view = nil
    package.preload.magic_story = function()
        local open_story = assert(loadfile(story_path))()
        return function(std, slot, options)
            local story, issue = open_story(std, slot, options)
            if slot == "magic-story-primary" then state.story = story end
            return story, issue
        end
    end
    package.preload.equipment_preference = function() return assert(loadfile(preference_path))() end
    package.preload.trial = function() return assert(loadfile(package_dir .. "/trial.lua"))() end
    package.preload.floor_recovery = function()
        return assert(loadfile(package_dir .. "/floor_recovery.lua"))()
    end
    package.preload.skills_view = function()
        return assert(loadfile(package_dir .. "/skills_view.lua"))()
    end
    local mod = {}
    function mod:on_map_load(fn) callbacks.load = fn; return true end
    function mod:on_map_unload(fn) callbacks.unload = fn; return true end
    function mod:on_key(key, fn) callbacks.keys[key] = fn; return true end
    function mod:handle(name, fn) callbacks.handlers[name] = fn; return true end
    dluma.mod = function() return mod end
    assert(loadfile(main_path))()
    assert(callbacks.load and callbacks.unload and callbacks.keys["34"])
    for _, handler in ipairs({"session1-reveal", "checkpoint-reached", "ward-granted", "ward-equipment-granted"}) do
        assert(type(callbacks.handlers[handler]) == "function", "missing authored handler " .. handler)
    end
    callbacks.load()
    local function emit(handler, phase, generation)
        local fn = assert(callbacks.handlers[handler], "missing handler " .. handler)
        fn(nil, {source_kind = 2, map_generation = generation or 7, quest_id = quest, phase_id = phase})
    end
    local function count(phase)
        local result = 0
        for _, value in ipairs(calls) do if value == phase then result = result + 1 end end
        return result
    end
    local function durable_gate()
        local record = assert(dluma.std.progress_load("magic-story-primary"))
        return record.data:sub(1, 8)
    end
    local function pending()
        local total = 0
        for _, item in ipairs(timers) do
            if not item.cancelled and not item.fired then total = total + 1 end
        end
        return total
    end
    local function flush()
        for _, item in ipairs(timers) do
            if not item.cancelled and not item.fired then
                item.fired = true
                item.callback()
                return true
            end
        end
        return false
    end
    return state, callbacks, emit, count, durable_gate, pending, flush, calls
end

local function capture_retry(story)
    local slot_row = {session="fixture-session", revision=1, checkpoint="fixture-checkpoint"}
    local slot = assert(dluma.std.new_secondary_slot_controller({
        read_secondary_slot=function() return slot_row end,
        apply_secondary_slot=function() error("unchanged slot must not be written") end,
    }, 4))
    local retry = assert(dluma.std.new_project_retry_controller(slot, assert(story.retry_provider())))
    local token = assert(retry.capture_checkpoint())
    return function()
        slot_row.restored_checkpoint, slot_row.retry_sequence = slot_row.checkpoint, 1
        assert(retry.restore_checkpoint(token))
        retry.close()
        slot.close()
    end
end

-- A failed acknowledgement must not queue the award. Explicit resume retries
-- persistence for the same purchase, and an accepted award queues only once.
do
    local state, callbacks, emit, count, durable, pending, flush, calls = setup()
    emit("session1-reveal", "MagicReveal")
    assert(durable() == "MST1\n20\n")
    callbacks.keys["34"](nil, true)
    assert(durable() == "MST1\n21\n" and count("WardGranted") == 1)
    emit("ward-granted", "WardGranted", 6)
    assert(durable() == "MST1\n21\n" and count("GrantTrialWand") == 0 and pending() == 0)
    state.fail_write = true
    emit("ward-granted", "WardGranted")
    assert(durable() == "MST1\n21\n" and count("GrantTrialWand") == 0 and pending() == 0)
    callbacks.keys["34"](nil, true)
    assert(durable() == "MST1\n22\n" and count("GrantTrialWand") == 0 and pending() == 1)
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    assert(pending() == 1 and state.scheduled == 1 and count("GrantTrialWand") == 0)
    assert(flush() and pending() == 0)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 1)
    emit("session1-reveal", "MagicReveal")
    assert(count("MagicTrainingComplete") == 0 and count("GrantTrialWand") == 1)
    emit("ward-equipment-granted", "WardEquipmentGranted", 6)
    local before_training = state.story.snapshot().skill
    assert(count("MagicTrainingComplete") == 0 and before_training.progression.level == 2
        and before_training.progression.xp == 25 and before_training.skills.points == 0)
    -- The native grant has already occurred. A failed project save may be
    -- retried by the same acknowledgement without issuing another grant.
    state.fail_write = true
    emit("ward-equipment-granted", "WardEquipmentGranted")
    local after_failed_save = state.story.snapshot().skill
    assert(after_failed_save.progression.level == 2 and after_failed_save.progression.xp == 25
        and after_failed_save.skills.points == 0 and count("GrantTrialWand") == 1)
    emit("ward-equipment-granted", "WardEquipmentGranted")
    local trained = state.story.snapshot().skill
    assert(trained.progression.level == 3 and trained.progression.xp == 25
        and trained.skills.points == 1 and trained.skills.ranks.ward == 1)
    local saved_training = assert(dluma.std.progress_load("magic-story-primary")).data
    emit("ward-granted", "WardGranted")
    emit("session1-reveal", "MagicReveal")
    emit("ward-equipment-granted", "WardEquipmentGranted")
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == saved_training)
    assert(count("GrantTrialWand") == 1 and count("MagicTrainingComplete") == 0)
    assert(pending() == 0 and state.scheduled == 1 and not flush() and #calls == 2)
    callbacks.unload()
    callbacks.load()
    emit("session1-reveal", "MagicReveal")
    emit("ward-granted", "WardGranted")
    callbacks.keys["34"](nil, true)
    assert(durable() == "MST1\n22\n" and #calls == 2 and pending() == 0 and not flush())
    local reopened = state.story.snapshot().skill
    assert(reopened.progression.level == 3 and reopened.progression.xp == 25
        and reopened.skills.points == 1 and reopened.skills.ranks.ward == 1)
    callbacks.unload()
end

-- A callback without an accepted native award cannot trigger training.
do
    local state, callbacks, emit, count = setup()
    emit("session1-reveal", "MagicReveal")
    emit("ward-equipment-granted", "WardEquipmentGranted")
    assert(count("GrantTrialWand") == 0)
    local skills = state.story.snapshot().skill
    assert(skills.progression.level == 2 and skills.progression.xp == 25
        and skills.skills.points == 1 and skills.skills.ranks.ward == nil)
    callbacks.unload()
end

-- An accepted award may complete after Retry replaced its story delivery.
-- The stale native callback must not train restored progression.
do
    local state, callbacks, emit, count, _, pending, flush = setup()
    emit("session1-reveal", "MagicReveal")
    local restore = capture_retry(state.story)
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    assert(pending() == 1 and flush() and count("GrantTrialWand") == 1)
    restore()
    emit("ward-equipment-granted", "WardEquipmentGranted")
    local skills = state.story.snapshot().skill
    assert(skills.progression.level == 2 and skills.progression.xp == 25
        and skills.skills.points == 1 and skills.skills.ranks.ward == nil
        and count("GrantTrialWand") == 1 and count("WardGranted") == 1)
    callbacks.unload()
end

-- A rejected award queue can be retried once with the QA input. After an
-- accepted request, repeated input and callbacks do not queue another one.
do
    local state, callbacks, emit, count, durable, pending, flush = setup()
    emit("session1-reveal", "MagicReveal")
    callbacks.keys["34"](nil, true)
    state.refuse_award = true
    emit("ward-granted", "WardGranted")
    assert(durable() == "MST1\n22\n" and count("GrantTrialWand") == 0 and pending() == 1)
    assert(flush() and count("GrantTrialWand") == 1 and pending() == 0)
    callbacks.keys["34"](nil, true)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 1 and pending() == 1)
    callbacks.keys["34"](nil, true)
    assert(pending() == 1 and state.scheduled == 2)
    assert(flush() and count("GrantTrialWand") == 2 and pending() == 0)
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    assert(count("GrantTrialWand") == 2)
    callbacks.unload()
end

-- A confirmed Retry can restore pre-Ward state while the deferred grant is
-- still pending. Use the real story provider and coordinator with a fake receipt.
do
    local state, callbacks, emit, count, durable, pending, flush = setup()
    emit("session1-reveal", "MagicReveal")
    local restore = capture_retry(state.story)
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    assert(durable() == "MST1\n22\n" and pending() == 1)
    restore()
    assert(durable() == "MST1\n20\n" and flush())
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0 and pending() == 0)
    callbacks.unload()
end

-- An accepted native Ward request has no cancellation receipt. Retry cannot
-- transfer its late callback to a later purchase of the same named phase.
for _, callback_first in ipairs({true, false}) do
    local state, callbacks, emit, count, durable, pending, flush = setup()
    emit("session1-reveal", "MagicReveal")
    local restore = capture_retry(state.story)
    callbacks.keys["34"](nil, true)
    assert(durable() == "MST1\n21\n" and count("WardGranted") == 1)
    restore()
    assert(durable() == "MST1\n20\n" and state.story.snapshot().skill.skills.points == 1)
    if callback_first then emit("ward-granted", "WardGranted") end -- Original accepted transition.
    assert(durable() == "MST1\n20\n" and count("GrantTrialWand") == 0 and pending() == 0)
    callbacks.keys["34"](nil, true) -- Must not create an ambiguous new purchase.
    assert(durable() == "MST1\n20\n" and state.story.snapshot().skill.skills.points == 1
        and state.story.snapshot().skill.skills.ranks.ward == nil
        and count("WardGranted") == 1 and count("GrantTrialWand") == 0 and pending() == 0)
    emit("ward-granted", "WardGranted")
    assert(durable() == "MST1\n20\n" and count("GrantTrialWand") == 0 and pending() == 0 and not flush())
    callbacks.unload()
end

-- A checkpoint can include the purchase but precede its acknowledgment.
-- Neither an old native callback nor explicit resume can acknowledge it.
do
    local state, callbacks, emit, count, durable, pending, flush = setup()
    emit("session1-reveal", "MagicReveal")
    callbacks.keys["34"](nil, true)
    assert(durable() == "MST1\n21\n" and count("WardGranted") == 1)
    local restore = capture_retry(state.story)
    emit("ward-granted", "WardGranted")
    assert(durable() == "MST1\n22\n" and pending() == 1)
    restore()
    assert(durable() == "MST1\n21\n")
    emit("ward-granted", "WardGranted")
    callbacks.keys["34"](nil, true)
    assert(flush() and pending() == 0 and count("WardGranted") == 1 and count("GrantTrialWand") == 0)
    local skills = state.story.snapshot().skill.skills
    assert(durable() == "MST1\n21\n" and skills.points == 0 and skills.ranks.ward == 1)
    callbacks.unload()
end

-- An accepted timer belongs to its map generation and is cancelled on unload.
do
    local state, callbacks, emit, count, _, pending, flush = setup()
    emit("session1-reveal", "MagicReveal")
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    assert(pending() == 1 and count("GrantTrialWand") == 0)
    callbacks.unload()
    assert(state.cancelled == 1 and pending() == 0 and not flush())
    assert(count("GrantTrialWand") == 0)
end

print("PASS Ward native award fence")
