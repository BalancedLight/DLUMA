-- Use the real project progress bank with a fake scalar-storage host and a
-- fake inventory adapter. No Player inventory is accessed by this fixture.
local scalar, fail_storage_write = {}, false
local writes = 0
dluma = {
    hud = {},
    _source_fingerprint = function() return 7 end,
    script_scope = function() return "project" end,
    current_project = function() return "fixture-project" end,
    storage = {},
}
function dluma.storage.get(key)
    return scalar[key]
end
function dluma.storage.set(key, value)
    writes = writes + 1
    if fail_storage_write then
        fail_storage_write = false
        return nil, {code = "fixture_storage_failed"}
    end
    scalar[key] = value
    return true
end

local std = assert(loadfile("src/dlw_lua54_stdlib.lua"))().std
local new_story = assert(loadfile("examples/api-lab/magic_story.lua"))()
local new_equipment = assert(loadfile("examples/magic-story-trial/magic_equipment.lua"))()
local new_preference = assert(loadfile("examples/magic-story-trial/equipment_preference.lua"))()
local spec = assert(loadfile("examples/magic-story-trial/equipment_tiers.lua"))()
local function fail(code, value, problem)
    assert(value == nil and problem and problem.code == code,
        "expected " .. code .. ", got " .. tostring(problem and problem.code))
end

local story_slot, preference_slot = "story-slot", "equipment-pref"
local callbacks = {on_reveal = function() return true end, on_ward_gate = function() return true end}
local story = assert(new_story(std, story_slot, callbacks))
assert(story.signal() and story.unlock_ward())
local committed = story.snapshot()
assert(committed.reveal == 2 and committed.skill.skills.ranks.ward == 1)
local story_record = assert(std.progress_load(story_slot))
assert(std.progress_save("other-slot", {version = 4, checkpoint = "other", data = "preserve"}))

local original = {item_id = "Original", instance_id = "original-instance", condition = 41, quantity = 3, modifiers = {"rare", "shock"}}
local slot = {item_id = original.item_id, instance = original, revision = 0}
local reservations, releases, reads = 0, 0, 0
local fail_release, fail_reserve, lose_release_reply = false, false, false
local adapter = {}
function adapter.read_secondary_slot(index)
    assert(index == 4)
    reads = reads + 1
    local instance = slot.instance
    local result = {session="fixture-map-session",revision=slot.revision,
        checkpoint=slot.checkpoint,restored_checkpoint=slot.restored_checkpoint,retry_sequence=slot.retry_sequence,
        item=slot.item_id and {id=slot.item_id,
            instance_id=instance and instance.instance_id or "wand-instance",quantity=instance and instance.quantity or 1} or nil}
    if slot.reservation then
        result.reservation={id=slot.reservation.id,owned=true,
            displaced_instance_id=slot.displaced and slot.displaced.instance_id,
            use_policy=slot.reservation.use_policy,count_display=slot.reservation.count_display}
    end
    return result
end
function adapter.apply_secondary_slot(index, session, revision, request)
    assert(index == 4 and session == "fixture-map-session" and revision == slot.revision)
    if request.kind == "claim" then
        assert(slot.reservation == nil)
        reservations = reservations + 1
        if reservations > 1 then assert(assert(std.progress_load(preference_slot)).data == "enabled") end
        if fail_reserve then fail_reserve = false; return nil, {code = "fixture_reserve_failed"} end
        slot.displaced = slot.instance
        slot.item_id, slot.instance = request.item_id, nil
        slot.reservation = {id = "reservation-" .. reservations,
            use_policy = request.use_policy, count_display = request.count_display}
    elseif request.kind == "replace" then
        assert(slot.reservation)
        slot.item_id = request.item_id
    elseif request.kind == "release" then
        assert(slot.reservation)
        releases = releases + 1
        assert(assert(std.progress_load(preference_slot)).data == "disabled")
        if fail_release then fail_release = false; return nil, {code = "fixture_release_failed"} end
        slot.item_id = slot.displaced and slot.displaced.item_id or nil
        slot.instance, slot.displaced, slot.reservation = slot.displaced, nil, nil
        slot.revision = slot.revision + 1
        if lose_release_reply then lose_release_reply = false; return nil, {code = "fixture_reply_lost"} end
        return true
    elseif request.kind == "restore" then
        assert(slot.saved and request.checkpoint == slot.checkpoint and request.retry_sequence == slot.retry_sequence)
        assert(slot.instance == original and not slot.reservation)
        slot.displaced, slot.instance = original, nil
        slot.item_id = slot.saved.item_id
        slot.reservation = {id=slot.saved.id,use_policy=slot.saved.use_policy,count_display=slot.saved.count_display}
    else
        error("unexpected equipment request")
    end
    slot.revision = slot.revision + 1
    return true
end

local controller
local function open()
    if controller then assert(controller.close()) end
    controller = assert(std.new_secondary_slot_controller(adapter, 4))
    local equipment = assert(new_equipment(controller, spec))
    return assert(new_preference(std, story_slot, preference_slot, equipment))
end
local preference = open()
assert(preference.get() == true)
assert(preference.reconcile(story.snapshot()))
assert(slot.item_id == "DlumaRepeatCastTrial" and reservations == 1 and releases == 0)

-- A failed preference write does not invoke the inventory adapter.
local reads_before = reads
fail_storage_write = true
fail("fixture_storage_failed", preference.set(false, story.snapshot()))
assert(reads == reads_before and releases == 0 and preference.get() == true)
assert(slot.item_id == "DlumaRepeatCastTrial" and not std.progress_load(preference_slot))

-- A failed release leaves the committed opt-out for the next session.
fail_release = true
fail("fixture_release_failed", preference.set(false, story.snapshot()))
assert(preference.get() == false and assert(std.progress_load(preference_slot)).data == "disabled")
assert(slot.item_id == "DlumaRepeatCastTrial" and releases == 1)
assert(story.close())
story = assert(new_story(std, story_slot, callbacks))
preference = open()
assert(preference.get() == false and story.snapshot().skill.skills.ranks.ward == 1)
assert(preference.reconcile(story.snapshot()))
assert(releases == 2 and slot.reservation == nil and slot.instance == original)
assert(slot.instance.condition == 41 and slot.instance.quantity == 3 and slot.instance.modifiers[2] == "shock")
local write_count = writes
assert(preference.reconcile(story.snapshot()) and releases == 2 and writes == write_count)

-- Explicit re-equip is persisted before reservation, including on failure.
fail_reserve = true
fail("fixture_reserve_failed", preference.set(true, story.snapshot()))
assert(preference.get() == true and assert(std.progress_load(preference_slot)).data == "enabled")
assert(slot.item_id == "Original" and slot.instance == original and reservations == 2)
preference = open()
assert(preference.reconcile(story.snapshot()))
assert(slot.item_id == "DlumaRepeatCastTrial" and reservations == 3 and releases == 2)

-- A reply lost after release must not restore the displaced instance twice.
lose_release_reply = true
fail("fixture_reply_lost", preference.set(false, story.snapshot()))
assert(preference.get() == false and releases == 3 and slot.instance == original)
assert(story.close())
story = assert(new_story(std, story_slot, callbacks))
preference = open()
assert(preference.get() == false and preference.reconcile(story.snapshot()))
assert(preference.reconcile(story.snapshot()) and releases == 3 and slot.instance == original
    and slot.instance.condition == 41 and slot.instance.quantity == 3 and slot.instance.modifiers[2] == "shock")
assert(story.snapshot().skill.skills.ranks.ward == 1)
assert(preference.set(true, story.snapshot()) and reservations == 4 and slot.displaced == original)
preference = open()
assert(preference.reconcile(story.snapshot()) and reservations == 4)
assert(preference.set(false, story.snapshot()) and releases == 4 and slot.instance == original)
preference = open()
assert(preference.reconcile(story.snapshot()) and releases == 4 and slot.instance == original)

-- A Retry may restore an owned wand after its saved release preference. The
-- post-Retry policy reapplies that intent without writing progress or replaying.
for sequence, case in ipairs({"normal", "failed", "lost", "changed"}) do
    assert(preference.set(true, story.snapshot()))
    slot.checkpoint = "checkpoint-" .. case
    slot.saved = {item_id=slot.item_id,id=slot.reservation.id,
        use_policy=slot.reservation.use_policy,count_display=slot.reservation.count_display}
    local retry = assert(std.new_project_retry_controller(controller, assert(story.retry_provider())))
    local token = assert(retry.capture_checkpoint())
    assert(preference.set(false, story.snapshot()) and slot.instance == original)
    slot.restored_checkpoint, slot.retry_sequence = "wrong-checkpoint", sequence
    local wrong, wrong_problem = preference.restore_after_retry(retry, token, story)
    assert(wrong == nil and wrong_problem and slot.instance == original)
    slot.restored_checkpoint = slot.checkpoint
    local before_progress, before_releases = writes, releases
    fail("project_retry_sequence_changed", preference.restore_after_retry(retry, token, story, slot.retry_sequence + 1))
    assert(writes == before_progress and releases == before_releases and slot.instance == original and not slot.reservation)
    fail_release = case == "failed" or case == "changed"
    lose_release_reply = case == "lost"
    local completed, problem = preference.restore_after_retry(retry, token, story, slot.retry_sequence)
    assert(completed == true and writes == before_progress)
    if case == "normal" then
        assert(problem == nil and slot.instance == original and releases == before_releases + 1)
    else
        assert(problem and problem.code == (case == "lost" and "fixture_reply_lost" or "fixture_release_failed"))
        local before_wrong = releases
        fail("invalid_project_retry_token", preference.restore_after_retry(retry, {}, story, sequence))
        fail("project_retry_sequence_changed", preference.restore_after_retry(retry, token, story, sequence + 1))
        assert(releases == before_wrong and writes == before_progress)
        if case == "changed" then
            assert(preference.set(true, story.snapshot()))
            before_progress = writes
        end
        local resumed, resume_problem = preference.restore_after_retry(retry, token, story, sequence)
        assert(resumed and not resume_problem, resume_problem and resume_problem.code)
        if case == "changed" then
            assert(slot.reservation and slot.item_id == "DlumaRepeatCastTrial" and releases == before_releases + 1)
        else
            assert(slot.instance == original and releases == before_releases + (case == "failed" and 2 or 1))
        end
    end
    local after_releases = releases
    assert(preference.restore_after_retry(retry, token, story, slot.retry_sequence))
    assert(releases == after_releases and writes == before_progress)
    if case == "changed" then assert(preference.set(false, story.snapshot())) end
    assert(slot.instance == original and slot.instance.condition == 41
        and slot.instance.quantity == 3 and slot.instance.modifiers[2] == "shock")
    assert(story.snapshot().skill.skills.ranks.ward == 1)
    retry.close()
end

local story_after = assert(std.progress_load(story_slot))
assert(story_after.version == story_record.version and story_after.checkpoint == story_record.checkpoint
    and story_after.data == story_record.data and story.snapshot().skill.skills.ranks.ward == 1)
assert(assert(std.progress_load("other-slot")).data == "preserve")

-- Story restores notify listeners before Retry's final equipment check.
-- A listener cannot apply the saved release preference until that check ends.
do
    local acknowledged, retry_story = false, nil
    local listener_count, nested_result, nested_problem = 0, nil, nil
    retry_story = assert(new_story(std, "notification-story", {
        on_reveal = function() return true end,
        on_ward_gate = function() return acknowledged end,
        on_change = function(event)
            if event.kind ~= "restore" then return end
            listener_count = listener_count + 1
            nested_result, nested_problem = preference.reconcile(retry_story.snapshot())
        end,
    }))
    assert(retry_story.signal())
    assert(retry_story.rank_provider().unlock("ward"))
    assert(retry_story.snapshot().ward_gate == 1)
    assert(preference.set(true, retry_story.snapshot()))
    slot.checkpoint = "checkpoint-notification"
    slot.saved = {item_id=slot.item_id,id=slot.reservation.id,
        use_policy=slot.reservation.use_policy,count_display=slot.reservation.count_display}
    local retry = assert(std.new_project_retry_controller(controller, assert(retry_story.retry_provider())))
    local token = assert(retry.capture_checkpoint(slot.checkpoint))
    acknowledged = true
    assert(retry_story.resume() and retry_story.snapshot().ward_gate == 2)
    assert(preference.set(false, retry_story.snapshot()) and slot.instance == original)
    slot.restored_checkpoint, slot.retry_sequence = slot.checkpoint, 5
    local releases_before = releases
    local restored, problem = preference.restore_after_retry(retry, token, retry_story, 5)
    assert(restored and not problem, problem and problem.code)
    assert(listener_count == 1 and nested_result == nil and nested_problem.code == "magic_equipment_preference_busy")
    local restored_story = retry_story.snapshot()
    assert(restored_story.ward_gate == 1 and restored_story.skill.skills.ranks.ward == 1
        and restored_story.skill.skills.points == 0 and slot.instance == original)
    assert(releases == releases_before + 1 and preference.get() == false)
    assert(preference.restore_after_retry(retry, token, retry_story, 5))
    assert(releases == releases_before + 1 and listener_count == 1)
    assert(retry.close() and retry_story.close())
end

-- Unknown records and overlapping story/preference slots fail without writes.
fail("magic_equipment_preference_invalid_options", new_preference(std, story_slot, story_slot,
    assert(new_equipment(controller, spec))))
assert(std.progress_save("foreign-pref", {version = 3, checkpoint = "other", data = "unchanged"}))
local other = assert(new_preference(std, story_slot, "foreign-pref", assert(new_equipment(controller, spec))))
reads_before, write_count = reads, writes
fail("magic_equipment_preference_incompatible", other.set(false, story.snapshot()))
assert(reads == reads_before and writes == write_count and assert(std.progress_load("foreign-pref")).data == "unchanged")

-- Storage-only mode persists intent without an inventory adapter.
local storage_only = assert(new_preference(std, story_slot, "storage-only", nil))
assert(storage_only.get() == true)
reads_before = reads
fail_storage_write = true
fail("fixture_storage_failed", storage_only.set(false, story.snapshot()))
assert(not std.progress_load("storage-only") and storage_only.get() == true and reads == reads_before)
assert(storage_only.set(false, story.snapshot()))
assert(assert(std.progress_load("storage-only")).data == "disabled" and reads == reads_before)
storage_only = assert(new_preference(std, story_slot, "storage-only", nil))
assert(storage_only.get() == false)
fail("unsupported_capability", storage_only.reconcile(story.snapshot()))
assert(reads == reads_before and story.snapshot().skill.skills.ranks.ward == 1)
assert(storage_only.set(true, story.snapshot()))
assert(assert(std.progress_load("storage-only")).data == "enabled" and reads == reads_before)
storage_only = assert(new_preference(std, story_slot, "storage-only", nil))
assert(storage_only.get() == true)
fail("unsupported_capability", storage_only.reconcile(story.snapshot()))
assert(assert(std.progress_load(story_slot)).data == story_record.data)

assert(controller.close() and story.close())
print("PASS persistent magic equipment preference")
