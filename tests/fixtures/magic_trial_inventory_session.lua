-- Real Lab entrypoint and progress store with an injected inventory test adapter.
local package_dir = arg and arg[1] or "examples/magic-story-trial"
local story_path = arg and arg[1] and package_dir .. "/magic_story.lua" or "examples/api-lab/magic_story.lua"
local quest = "Quest_DlumaMagicSession1"
local checkpoint_id = "MagicRespawnCheckpoint"

local function copy(value)
    if type(value) ~= "table" then return value end
    local result = {}
    for key, item in pairs(value) do result[key] = copy(item) end
    return result
end

local function setup(with_adapter, map_name, initial_retry, with_skills)
    local callbacks, storage, quest_calls, timers = {keys={}, handlers={}}, {}, {}, {}
    local state = {
        reads=0, writes=0, claims=0, restores=0, releases=0,
        row={session="lab-session", revision=1, checkpoint=checkpoint_id,
            item={id="Throwable_ThrowingKnifeAGen", instance_id="knife-1", quantity=1}},
    }
    if initial_retry then
        state.row.restored_checkpoint = checkpoint_id
        state.row.retry_sequence = initial_retry
    end
    local map = {map=map_name or "dluma_api_lab", project="fixture-project", map_generation=7}
    local adapter = {}
    function adapter.read_secondary_slot(slot)
        assert(slot == 4)
        state.reads = state.reads + 1
        return copy(state.row)
    end
    function adapter.apply_secondary_slot(slot, session, revision, request)
        assert(slot == 4 and session == state.row.session and revision == state.row.revision)
        state.writes = state.writes + 1
        if request.kind == "claim" then
            assert(not state.row.reservation)
            state.claims = state.claims + 1
            state.displaced = copy(state.row.item)
            state.row.item = {id=request.item_id, instance_id="wand-1", quantity=1}
            state.row.reservation = {id="reservation-1", owned=true,
                displaced_instance_id=state.displaced and state.displaced.instance_id,
                use_policy=request.use_policy, count_display=request.count_display}
        elseif request.kind == "restore" then
            assert(request.checkpoint == checkpoint_id and request.retry_sequence == state.row.retry_sequence)
            assert(state.row.reservation and state.row.reservation.displaced_instance_id == "knife-1")
            state.restores = state.restores + 1
            state.row.item = copy(state.displaced)
            state.row.reservation = nil
            state.displaced = nil
        elseif request.kind == "release" then
            state.releases = state.releases + 1
            state.row.item = copy(state.displaced)
            state.row.reservation = nil
            state.displaced = nil
        else
            error("unexpected slot operation " .. tostring(request.kind))
        end
        state.row.revision = revision + 1
        return true
    end

    dluma = {
        hud={}, _source_fingerprint=function() return 7 end,
        script_scope=function() return "project" end,
        current_project=function() return "fixture-project" end,
        storage={}, timer={}, quests={},
        map={current=function() return map end,
             is_current=function(value)
                 return not state.stale and (value == map or value == map.map_generation)
             end},
        log=function(_, message) state.log = (state.log or "") .. message .. "\n" end,
    }
    function dluma.storage.get(key) return storage[key] end
    function dluma.storage.set(key, value)
        if state.fail_storage then
            state.fail_storage = false
            return nil, {code="fixture_storage_failed"}
        end
        state.storage_writes = (state.storage_writes or 0) + 1
        storage[key] = value
        return true
    end
    function dluma.timer.after_game(_, callback)
        timers[#timers + 1] = callback
        return #timers
    end
    function dluma.timer.cancel(token) timers[token] = false; return true end
    function dluma.quests.advance_to_phase(quest_id, phase_id)
        assert(quest_id == quest)
        quest_calls[#quest_calls + 1] = phase_id
        if state.refuse_resume and phase_id == "ResumeWardCheckpoint" then
            state.refuse_resume = false
            return nil, {code="fixture_resume_refused"}
        end
        return true
    end
    local api = assert(loadfile("src/dlw_lua54_stdlib.lua"))()
    dluma.std, dluma.xui = api.std, api.xui

    for _, name in ipairs({"magic_story", "equipment_preference", "magic_equipment",
                           "equipment_tiers", "floor_recovery", "skills_view", "trial"}) do
        package.loaded[name] = nil
    end
    package.preload.magic_story = function()
        local open_story = assert(loadfile(story_path))()
        return function(std, slot, options)
            local story, issue = open_story(std, slot, options)
            if slot == "magic-story-primary" then state.story = story end
            return story, issue
        end
    end
    for _, name in ipairs({"equipment_preference", "magic_equipment", "equipment_tiers", "skills_view"}) do
        package.preload[name] = function() return assert(loadfile(package_dir .. "/" .. name .. ".lua"))() end
    end
    package.preload.floor_recovery = function()
        return function(_, award_observed, request_landing)
            state.award_observed = award_observed
            state.request_landing = request_landing
            return {close=function() state.recovery_closed = true end}
        end
    end
    local mod = {}
    function mod:on_map_load(fn) callbacks.load = fn; return true end
    function mod:on_map_unload(fn) callbacks.unload = fn; return true end
    function mod:on_update(fn) callbacks.update = fn; return true end
    function mod:on_key(key, fn) callbacks.keys[key] = fn; return true end
    function mod:handle(name, fn) callbacks.handlers[name] = fn; return true end
    dluma.mod = function() return mod end

    local start_trial = assert(loadfile(package_dir .. "/trial.lua"))()
    local open_inventory
    if with_adapter then
        open_inventory = function(current)
            assert(current == map)
            state.opens = (state.opens or 0) + 1
            return adapter
        end
    end
    local subscribe_skills
    if with_skills then
        subscribe_skills = function(current, open)
            assert(current == map and type(open) == "function")
            state.open_skills = open
            state.subscriptions = (state.subscriptions or 0) + 1
            return function()
                state.detaches = (state.detaches or 0) + 1
            end
        end
    end
    assert(start_trial(open_inventory, subscribe_skills))
    assert(callbacks.load and callbacks.unload and callbacks.keys["34"])
    if with_adapter then assert(callbacks.update) end
    callbacks.load()

    local function emit(handler, phase, generation, arguments, quest_id)
        local fn = assert(callbacks.handlers[handler])
        fn(nil, {source_kind=2, map_generation=generation or 7, quest_id=quest_id or quest,
            phase_id=phase, arguments=arguments})
    end
    local function update()
        if callbacks.update then callbacks.update({game_paused=false}, 0.25) end
    end
    local function count(phase)
        local total = 0
        for _, name in ipairs(quest_calls) do if name == phase then total = total + 1 end end
        return total
    end
    return state, callbacks, emit, update, count, timers
end

-- The authored lesson unlocks Ward without a Skills owner or QA input.
-- The floor-recovery callback and quest phase queue are test doubles.
do
    local state, callbacks, emit, _, count, timers = setup(false)
    local trained_id = "WardTrainedCheckpoint"
    local lesson = {checkpoint_id=checkpoint_id}
    local trained = {checkpoint_id=trained_id}
    local function snapshot()
        return assert(state.story.snapshot())
    end
    local function saved()
        return assert(dluma.std.progress_load("magic-story-primary")).data
    end

    assert(not state.story.is_revealed() and snapshot().skill.skills.ranks.ward == nil)
    emit("session1-ward-lesson", "Session1WardLesson", 7, lesson)
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 7, trained)
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
    emit("session1-ward-practice", "WardPracticeII", 7, trained)
    assert(not state.story.is_revealed() and count("WardGranted") == 0)
    emit("session1-reveal", "MagicReveal")
    assert(state.story.is_revealed() and snapshot().skill.skills.points == 1)
    emit("session1-ward-lesson", "Session1WardLesson", 7, lesson)
    assert(count("WardGranted") == 0)
    emit("checkpoint-reached", "CheckpointReached", 6, lesson)
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id="wrong"})
    emit("checkpoint-reached", "CheckpointReached", 7, lesson)
    assert(state.request_landing and not state.award_observed())

    emit("session1-ward-lesson", "Session1WardLesson", 6, lesson)
    emit("session1-ward-lesson", "Session1WardLesson", 7, {checkpoint_id="wrong"})
    emit("session1-ward-lesson", "Session1WardLesson", 7, lesson, "foreign-quest")
    state.stale = true
    emit("session1-ward-lesson", "Session1WardLesson", 7, lesson)
    state.stale = false
    assert(count("WardGranted") == 0 and snapshot().skill.skills.points == 1)
    emit("session1-ward-lesson", "Session1WardLesson", 7, lesson)
    local lesson_saved = saved()
    assert(count("WardGranted") == 1 and snapshot().skill.skills.ranks.ward == 1
        and snapshot().skill.skills.points == 0)
    local lesson_writes = state.storage_writes
    emit("session1-ward-lesson", "Session1WardLesson", 7, lesson)
    assert(count("WardGranted") == 1 and saved() == lesson_saved
        and state.storage_writes == lesson_writes)
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 7, trained)
    assert(not state.log:find("project checkpoint captured", 1, true))

    emit("ward-granted", "WardGranted")
    assert(type(timers[1]) == "function")
    timers[1]()
    timers[1] = false
    assert(count("GrantTrialWand") == 1)
    emit("ward-equipment-granted", "WardEquipmentGranted")
    assert(state.award_observed() and snapshot().skill.progression.level == 3
        and snapshot().skill.skills.ranks.ward == 1 and snapshot().skill.skills.points == 1)
    emit("session1-ward-practice", "WardPracticeII", 7, trained)
    assert(snapshot().skill.skills.ranks.ward == 1 and snapshot().skill.skills.points == 1)
    emit("ward-equipment-granted", "WardEquipmentGranted")
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 6, trained)
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 7, {checkpoint_id="wrong"})
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 7, trained, "foreign-quest")
    assert(not state.log:find("project checkpoint captured", 1, true))
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 7, trained)
    local captured = saved()
    assert(state.log:find("project checkpoint captured " .. trained_id, 1, true))
    emit("ward-checkpoint-captured", "WardTrainedCheckpointReached", 7, trained)
    assert(saved() == captured and count("GrantTrialWand") == 1)

    emit("session1-ward-practice", "WardPracticeII", 6, trained)
    emit("session1-ward-practice", "WardPracticeII", 7, {checkpoint_id="wrong"})
    emit("session1-ward-practice", "WardPracticeII", 7, trained, "foreign-quest")
    state.stale = true
    emit("session1-ward-practice", "WardPracticeII", 7, trained)
    state.stale = false
    assert(saved() == captured and snapshot().skill.skills.ranks.ward == 1)
    emit("session1-ward-practice", "WardPracticeII", 7, trained)
    local upgraded = saved()
    assert(upgraded ~= captured and snapshot().skill.skills.ranks.ward == 2
        and count("GrantTrialWand") == 1)
    local practice_writes = state.storage_writes
    emit("session1-ward-practice", "WardPracticeII", 7, trained)
    assert(saved() == upgraded and state.storage_writes == practice_writes)
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
    emit("ward-checkpoint-resumed", "WardCheckpointReplay", 7, trained)
    assert(saved() == upgraded)
    state.refuse_resume = true
    local queued, issue = state.request_landing()
    assert(not queued and issue.code == "fixture_resume_refused")
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
    assert(saved() == upgraded)
    assert(state.request_landing())
    emit("ward-checkpoint-resumed", "WardCheckpointReplay", 7, trained)
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 6, trained)
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, {checkpoint_id="wrong"})
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained, "foreign-quest")
    state.stale = true
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
    state.stale = false
    assert(saved() == upgraded)

    local writes_before = state.storage_writes
    state.fail_storage = true
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
    assert(saved() == upgraded and state.storage_writes == writes_before)
    assert(state.log:find("project checkpoint restore", 1, true))
    emit("ward-checkpoint-resumed", "WardCheckpointReplay", 7, trained)
    assert(saved() == captured and state.storage_writes == writes_before + 1
        and snapshot().skill.skills.ranks.ward == 1 and snapshot().skill.skills.points == 1)
    local restored_writes = state.storage_writes
    emit("session1-ward-practice", "WardPracticeII", 7, trained)
    assert(saved() == captured and state.storage_writes == restored_writes
        and snapshot().skill.skills.ranks.ward == 1 and snapshot().skill.skills.points == 1)
    local provider = assert(state.story.rank_provider())
    assert(provider.unlock("ward"))
    local later = saved()
    local writes_after = state.storage_writes
    assert(state.request_landing())
    for _ = 1, 3 do
        emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
        emit("ward-checkpoint-resumed", "WardCheckpointReplay", 7, trained)
        emit("ward-equipment-granted", "WardEquipmentGranted")
        emit("session1-ward-lesson", "Session1WardLesson", 7, lesson)
        emit("session1-ward-practice", "WardPracticeII", 7, trained)
    end
    assert(saved() == later and state.storage_writes == writes_after
        and snapshot().skill.skills.ranks.ward == 2 and count("GrantTrialWand") == 1)
    callbacks.unload()
    assert(state.recovery_closed)
    local stale, stale_issue = state.request_landing()
    assert(not stale and stale_issue.code == "magic_trial_stale")
    emit("ward-checkpoint-resumed", "ResumeWardCheckpoint", 7, trained)
    assert(saved() == later)
    print("PASS authored lesson and project checkpoint replay")
end

-- An optional Skills owner retains control of the purchase.
do
    local state, callbacks, emit, _, count = setup(false, nil, nil, true)
    emit("session1-reveal", "MagicReveal")
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id=checkpoint_id})
    emit("session1-ward-lesson", "Session1WardLesson", 7, {checkpoint_id=checkpoint_id})
    emit("session1-ward-practice", "WardPracticeII", 7, {checkpoint_id="WardTrainedCheckpoint"})
    local skills = state.story.snapshot().skill.skills
    assert(skills.points == 1 and skills.ranks.ward == nil and count("WardGranted") == 0)
    callbacks.unload()
end

-- A host without an inventory adapter follows the existing native award route.
do
    local state, callbacks, emit, update, count = setup(false)
    emit("session1-reveal", "MagicReveal")
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id=checkpoint_id})
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    update()
    assert(state.reads == 0 and state.writes == 0 and count("WardGranted") == 1)
    callbacks.unload()
end

-- A different map does not open a slot adapter.
do
    local state, callbacks, emit, _, count = setup(true, "other-map")
    assert((state.opens or 0) == 0 and state.reads == 0 and state.writes == 0)
    emit("session1-reveal", "MagicReveal")
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id=checkpoint_id})
    emit("session1-ward-lesson", "Session1WardLesson", 7, {checkpoint_id=checkpoint_id})
    assert(state.story == nil and count("WardGranted") == 0)
    callbacks.unload()
end

-- One native Ward acknowledgement claims the slot; a confirmed Retry restores
-- the captured pre-purchase progression and exact displaced item once.
do
    local state, callbacks, emit, update, count = setup(true)
    assert(state.opens == 1)
    emit("session1-reveal", "MagicReveal")
    emit("checkpoint-reached", "CheckpointReached", 6, {checkpoint_id=checkpoint_id})
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id="wrong"})
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id=checkpoint_id})
    local before = assert(dluma.std.progress_load("magic-story-primary")).data
    assert(state.story.snapshot().skill.skills.points == 1)
    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    callbacks.update({game_paused=true}, 0.25)
    assert(state.claims == 0)
    state.stale = true
    update()
    assert(state.claims == 0)
    state.stale = false
    update()
    assert(state.claims == 1 and state.row.item.id == "DlumaRepeatCastTrial")
    assert(state.row.reservation.displaced_instance_id == "knife-1")
    assert(state.story.snapshot().skill.progression.level == 3
        and state.story.snapshot().skill.skills.points == 1)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0)

    local purchased = assert(dluma.std.progress_load("magic-story-primary")).data
    assert(purchased ~= before and state.story.snapshot().skill.skills.ranks.ward == 1)
    for _ = 1, 3 do update() end
    assert(state.claims == 1 and state.restores == 0 and state.writes == 1)
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == purchased)

    -- An unrelated checkpoint is never a receipt for this authored capture.
    state.row.restored_checkpoint, state.row.retry_sequence = "other-checkpoint", 1
    update()
    assert(state.restores == 0 and state.row.item.id == "DlumaRepeatCastTrial")
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == purchased)

    -- A matching receipt cannot take over a foreign reservation.
    state.row.restored_checkpoint = checkpoint_id
    state.row.reservation.owned = false
    update()
    assert(state.restores == 0 and state.row.item.id == "DlumaRepeatCastTrial")
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == purchased)
    state.row.reservation.owned = true

    state.row.restored_checkpoint, state.row.retry_sequence = checkpoint_id, 1
    update()
    assert(state.restores == 1 and state.row.item.id == "Throwable_ThrowingKnifeAGen")
    assert(state.row.item.instance_id == "knife-1" and state.row.item.quantity == 1)
    assert(not state.row.reservation and state.story.snapshot().skill.skills.points == 1)
    assert(state.story.snapshot().skill.skills.ranks.ward == nil)
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == before)
    for _ = 1, 3 do update() end
    assert(state.claims == 1 and state.restores == 1 and state.writes == 2)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0)
    emit("ward-granted", "WardGranted")
    callbacks.keys["34"](nil, true)
    update()
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0 and state.writes == 2)
    callbacks.unload()
end

-- A receipt observed before checkpoint capture is the baseline, not a
-- new Retry of this captured state. The next sequence still restores it.
do
    local state, callbacks, emit, update, count = setup(true, nil, 6)
    emit("session1-reveal", "MagicReveal")
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id=checkpoint_id})
    local before = assert(dluma.std.progress_load("magic-story-primary")).data
    for _ = 1, 3 do update() end
    assert(state.writes == 0 and state.restores == 0)
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == before)

    callbacks.keys["34"](nil, true)
    emit("ward-granted", "WardGranted")
    update()
    assert(state.claims == 1 and state.restores == 0 and state.row.item.id == "DlumaRepeatCastTrial")
    assert(state.story.snapshot().skill.skills.ranks.ward == 1)
    for _ = 1, 3 do update() end
    assert(state.claims == 1 and state.restores == 0 and state.writes == 1)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0)

    state.row.retry_sequence = 7
    update()
    assert(state.restores == 1 and state.writes == 2)
    assert(state.row.item.id == "Throwable_ThrowingKnifeAGen"
        and state.row.item.instance_id == "knife-1" and state.row.item.quantity == 1)
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == before)
    assert(state.story.snapshot().skill.skills.ranks.ward == nil
        and state.story.snapshot().skill.skills.points == 1)
    for _ = 1, 3 do update() end
    assert(state.claims == 1 and state.restores == 1 and state.writes == 2)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0)
    callbacks.unload()
end

-- The Skills owner projects the same story used by the authored quest and
-- inventory Retry. The owner supplies input and screen lifecycle.
do
    local state, callbacks, emit, update, count = setup(true, nil, nil, true)
    local controls = {
        entry="/screen/G_Tabs/ApiLabMagicEntry/G_Inner/B_Btn",
        purchase="/screen/ApiLabMagicPage/WardPurchase",
        return_focus="/screen/G_Tabs/G_Legend/G_Inner/B_Btn",
    }
    local native = {generation=1, driver_visible=true, focus=controls.return_focus}
    local owner = {
        read_state=function() return native end,
        apply=function(generation, projection, focus)
            assert(generation == native.generation)
            if state.reject_apply then return nil, {code="fixture_skills_apply_refused"} end
            state.projection = projection
            state.render_count = (state.render_count or 0) + 1
            if focus then native.focus = focus end
            return true
        end,
        restore=function(generation, focus)
            assert(generation == native.generation)
            if state.reject_restore then return nil, {code="fixture_skills_restore_refused"} end
            state.restored_ui = (state.restored_ui or 0) + 1
            if focus then native.focus = focus end
            return true
        end,
    }
    assert(state.subscriptions == 1 and state.open_skills)
    local binding = assert(state.open_skills(owner))
    assert(not assert(binding.refresh()).entry_visible)
    emit("session1-reveal", "MagicReveal")
    emit("checkpoint-reached", "CheckpointReached", 7, {checkpoint_id=checkpoint_id})
    local before = assert(dluma.std.progress_load("magic-story-primary")).data
    callbacks.update({game_paused=true}, 0.25)
    assert(state.projection.entry_visible and state.projection.card.level == 2
        and state.projection.card.points == 1 and state.claims == 0)

    native.focus = controls.entry
    assert(binding.activate(controls.entry))
    assert(state.projection.details_visible and state.projection.detail.ward.rank == 0)
    local plan, ticket = binding.activate(controls.purchase)
    assert(plan and ticket)
    native.confirmation_ticket = ticket
    native.focus = "/screen/confirmation/Cancel"
    assert(binding.cancel(ticket))
    native.confirmation_ticket = nil
    assert(state.story.snapshot().skill.skills.points == 1 and count("WardGranted") == 0)

    native.focus = controls.purchase
    plan, ticket = binding.activate(controls.purchase)
    assert(plan and ticket)
    native.confirmation_ticket = ticket
    native.focus = "/screen/confirmation/Confirm"
    assert(binding.confirm(ticket))
    native.confirmation_ticket = nil
    assert(state.story.snapshot().skill.skills.ranks.ward == 1
        and state.story.snapshot().skill.skills.points == 0)
    assert(state.projection.detail.ward.rank == 1 and state.projection.detail.points == 0)
    assert(count("WardGranted") == 1)
    assert(not binding.confirm(ticket))
    emit("ward-granted", "WardGranted")
    update()
    callbacks.update({game_paused=true}, 0.25)
    assert(state.claims == 1 and count("GrantTrialWand") == 0)
    assert(state.projection.detail.ward.rank == 1 and state.projection.detail.points == 1)

    state.row.restored_checkpoint, state.row.retry_sequence = checkpoint_id, 1
    update()
    callbacks.update({game_paused=true}, 0.25)
    assert(state.restores == 1 and state.row.item.instance_id == "knife-1")
    assert(assert(dluma.std.progress_load("magic-story-primary")).data == before)
    assert(state.projection.detail.ward.rank == 0 and state.projection.detail.points == 1)
    assert(count("WardGranted") == 1 and count("GrantTrialWand") == 0)

    native.focus = controls.purchase
    state.reject_restore = true
    local closed, issue = binding.close()
    assert(not closed and issue.code == "fixture_skills_restore_refused")
    local reopened, reopen_issue = state.open_skills(owner)
    assert(not reopened and reopen_issue.code == "fixture_skills_restore_refused")
    assert(not binding.activate(controls.purchase))
    assert(not binding.confirm(ticket) and count("WardGranted") == 1)

    state.reject_restore = false
    assert(binding.close())
    assert(native.focus == controls.return_focus and state.restored_ui == 1)
    assert(binding.close() and state.restored_ui == 1)

    native.generation = 2
    state.reject_apply = true
    state.reject_restore = true
    local failed_mount, mount_issue = state.open_skills(owner)
    assert(not failed_mount and mount_issue.code == "fixture_skills_apply_refused")
    reopened, reopen_issue = state.open_skills(owner)
    assert(not reopened and reopen_issue.code == "fixture_skills_restore_refused")
    state.reject_apply = false
    state.reject_restore = false
    local fresh = assert(state.open_skills(owner))
    assert(state.restored_ui == 2 and assert(fresh.refresh()).entry_visible)
    assert(not binding.activate(controls.entry) and count("WardGranted") == 1)

    callbacks.unload()
    assert(state.detaches == 1)
    assert(not state.open_skills(owner))
    assert(not binding.refresh())
end

print("PASS Magic trial inventory session")
