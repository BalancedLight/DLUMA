-- Lab equipment policy against the real slot controller and a fake atomic host.
dluma={hud={},_source_fingerprint=function() return 7 end}
local std=assert(loadfile("src/dlw_lua54_stdlib.lua"))().std
local new_story=assert(loadfile("examples/api-lab/magic_story.lua"))()
local trial=(arg and arg[1]) or "examples/magic-story-trial"
local new_equipment=assert(loadfile(trial.."/magic_equipment.lua"))()
local spec=assert(loadfile(trial.."/equipment_tiers.lua"))()

local function copy(value)
    if type(value)~="table" then return value end
    local out={}; for k,v in pairs(value) do out[k]=copy(v) end; return out
end
local function failed(value,problem)
    assert(value==nil and type(problem)=="table" and type(problem.code)=="string")
end
local function snapshot(rank,reveal)
    return {reveal=reveal,skill={skills={ranks={ward=rank}}}}
end
local records={}
local storage={new_skill_registry=std.new_skill_registry}
function storage.progress_load(slot) return copy(records[slot]) end
function storage.progress_save(slot,value) records[slot]=copy(value); return true end

local function fixture(initial)
    local state={row={session="session-a",revision=1,item=copy(initial)},calls={reads=0,claim=0,replace=0,release=0},writes=0}
    local adapter={}
    function adapter.read_secondary_slot(slot)
        assert(slot==4); state.calls.reads=state.calls.reads+1
        if state.fail=="read" then state.fail=nil; return nil,{code="fixture_read_failed"} end
        return copy(state.row)
    end
    function adapter.apply_secondary_slot(slot,session,revision,request)
        assert(slot==4 and session==state.row.session and revision==state.row.revision)
        local kind=request.kind; state.calls[kind]=state.calls[kind]+1
        if state.fail==kind then state.fail=nil; return nil,{code="fixture_"..kind.."_failed"} end
        if kind=="claim" then
            assert(not state.row.reservation)
            state.displaced=copy(state.row.item)
            state.row.item={id=request.item_id,instance_id="owned-instance",quantity=1}
            state.row.reservation={id="owned-reservation",owned=true,use_policy=request.use_policy,
                count_display=request.count_display,displaced_instance_id=state.displaced and state.displaced.instance_id}
        elseif kind=="replace" then
            assert(state.row.reservation.owned and request.reservation_id==state.row.reservation.id
                and request.instance_id==state.row.item.instance_id)
            state.row.item.id=request.item_id
        elseif kind=="release" then
            assert(state.row.reservation.owned and request.reservation_id==state.row.reservation.id
                and request.instance_id==state.row.item.instance_id)
            state.row.item=copy(state.displaced);state.row.reservation=nil;state.displaced=nil
        else error("unexpected mutation "..tostring(kind)) end
        state.last=copy(request);state.row.revision=revision+1;state.writes=state.writes+1
        if state.fail==kind.."-lost" then state.fail=nil;return nil,{code="fixture_reply_lost"} end
        return true
    end
    local slot=assert(std.new_secondary_slot_controller(adapter,4))
    return state,slot,assert(new_equipment(slot,spec))
end

-- Real story gates equipment until the reveal and committed Ward purchase.
do
    local state,slot,equipment=fixture()
    local story=assert(new_story(storage,"equipment-story",{on_reveal=function() return true end,on_ward_gate=function() return false end}))
    assert(equipment.reconcile(story.snapshot()) and state.calls.reads==0)
    assert(story.signal() and equipment.reconcile(story.snapshot()) and state.writes==0)
    failed(story.unlock_ward())
    assert(equipment.reconcile(story.snapshot()))
    assert(state.row.item.id=="DlumaRepeatCastTrial" and state.calls.claim==1)
    assert(state.last.use_policy=="unlimited" and state.last.count_display=="hidden")
    assert(equipment.reconcile(story.snapshot()) and state.calls.claim==1)
    assert(story.close());slot.close()
end

-- Saved Ward progression drives both authored tiers while the quest gate
-- and the displaced item retain their identities throughout the upgrade.
do
    local original={id="Throwable_ThrowingKnifeAGen",instance_id="lab-knife",quantity=1}
    local state,slot,equipment=fixture(original)
    local gate_count=0
    local options={
        on_reveal=function() return true end,
        on_ward_gate=function()
            gate_count=gate_count+1
            return true
        end,
    }
    local story=assert(new_story(storage,"equipment-upgrade-story",options))
    failed(story.complete_ward_training())
    assert(story.signal())
    assert(story.unlock_ward() and gate_count==1)
    local first=story.snapshot()
    assert(first.ward_gate==2 and first.skill.skills.ranks.ward==1
        and first.skill.progression.level==2 and first.skill.progression.xp==25
        and first.skill.skills.points==0)
    assert(equipment.reconcile(first))
    assert(state.row.item.id==spec.tiers[1] and state.calls.claim==1
        and state.displaced.instance_id==original.instance_id
        and state.displaced.quantity==original.quantity)

    assert(story.complete_ward_training())
    local trained=story.snapshot()
    assert(trained.skill.progression.level==3 and trained.skill.progression.xp==25
        and trained.skill.skills.points==1 and trained.skill.skills.ranks.ward==1)
    local trained_data=records["equipment-upgrade-story"].data
    assert(story.complete_ward_training() and story.unlock_ward())
    assert(records["equipment-upgrade-story"].data==trained_data and gate_count==1)
    assert(story.close())

    story=assert(new_story(storage,"equipment-upgrade-story",options))
    trained=story.snapshot()
    assert(trained.skill.progression.level==3 and trained.skill.progression.xp==25
        and trained.skill.skills.points==1 and trained.skill.skills.ranks.ward==1)
    local provider=assert(story.rank_provider())
    assert(provider.preview_unlock("ward"))
    assert(provider.unlock("ward"))
    local upgraded=story.snapshot()
    assert(upgraded.skill.skills.ranks.ward==2 and upgraded.skill.skills.points==0
        and gate_count==1)
    assert(equipment.reconcile(upgraded))
    assert(state.calls.claim==1 and state.calls.replace==1 and state.row.item.id==spec.tiers[2]
        and state.row.reservation.displaced_instance_id==original.instance_id
        and state.displaced.instance_id==original.instance_id and state.displaced.quantity==1)
    assert(story.close())

    story=assert(new_story(storage,"equipment-upgrade-story",options))
    upgraded=story.snapshot()
    assert(upgraded.skill.skills.ranks.ward==2 and upgraded.skill.skills.points==0)
    assert(equipment.reconcile(upgraded) and state.calls.replace==1 and gate_count==1)
    assert(equipment.release())
    assert(equipment.release() and state.calls.release==1
        and state.row.item.id==original.id and state.row.item.instance_id==original.instance_id
        and state.row.item.quantity==original.quantity)
    assert(story.close())
    slot.close()
end

-- Upgrades preserve exact custody, and neither a downgrade nor foreign state is accepted.
do
    local original={id="OtherModItem",instance_id="original-instance",quantity=4}
    local state,slot,equipment=fixture(original)
    assert(equipment.reconcile(snapshot(1,2)))
    assert(state.displaced.id==original.id and state.displaced.instance_id==original.instance_id
        and state.displaced.quantity==original.quantity and state.row.reservation.displaced_instance_id==original.instance_id)
    local reservation=state.row.reservation.id
    state.fail="replace";failed(equipment.reconcile(snapshot(2,2)))
    assert(state.row.item.id=="DlumaRepeatCastTrial" and state.row.reservation.id==reservation)
    assert(equipment.reconcile(snapshot(2,2)))
    assert(state.row.item.id=="DlumaRepeatCastTrialII" and state.row.item.instance_id=="owned-instance"
        and state.row.reservation.id==reservation and state.displaced.instance_id==original.instance_id)
    local writes=state.writes
    failed(equipment.reconcile(snapshot(1,2)));failed(equipment.reconcile(snapshot(3,2)))
    assert(state.writes==writes and state.row.item.id=="DlumaRepeatCastTrialII")
    state.row.reservation.owned=false;failed(equipment.reconcile(snapshot(2,2)));failed(equipment.release())
    assert(state.writes==writes);state.row.reservation.owned=true
    state.row.reservation.use_policy="stock";failed(equipment.reconcile(snapshot(2,2)))
    state.row.reservation.use_policy="unlimited";state.row.reservation.count_display="stock"
    failed(equipment.reconcile(snapshot(2,2)));state.row.reservation.count_display="hidden"
    state.fail="read";failed(equipment.release());assert(state.writes==writes)
    state.fail="release";failed(equipment.release());assert(state.row.reservation and state.writes==writes)
    assert(equipment.release())
    assert(not state.row.reservation and state.row.item.id==original.id
        and state.row.item.instance_id==original.instance_id and state.row.item.quantity==original.quantity)
    assert(equipment.release() and state.calls.release==2)
    slot.close()
end

-- Failures can be retried, including uncertain results after atomic commit.
for _,kind in ipairs({"claim","claim-lost","replace-lost","release-lost"}) do
    local original={id="stock",instance_id="stock-instance",quantity=3}
    local state,slot,equipment=fixture(original)
    if kind=="replace-lost" or kind=="release-lost" then assert(equipment.reconcile(snapshot(1,2))) end
    state.fail=kind
    if kind=="release-lost" then failed(equipment.release());assert(equipment.release())
    elseif kind=="replace-lost" then failed(equipment.reconcile(snapshot(2,2)));assert(equipment.reconcile(snapshot(2,2)))
    else failed(equipment.reconcile(snapshot(1,2)));assert(equipment.reconcile(snapshot(1,2))) end
    if kind=="release-lost" then assert(not state.row.reservation and state.row.item.instance_id==original.instance_id)
    else assert(state.row.reservation.owned and state.row.item.id==(kind=="replace-lost" and "DlumaRepeatCastTrialII" or "DlumaRepeatCastTrial")) end
    slot.close()
end

-- Default presentation and use policies remain independent.
for _,case in ipairs({{use_policy="unlimited",count_display="stock"},{use_policy="stock",count_display="hidden"}}) do
    local state,slot=fixture()
    local equipment=assert(new_equipment(slot,{skill_id="ward",tiers=spec.tiers,
        use_policy=case.use_policy,count_display=case.count_display}))
    assert(equipment.reconcile(snapshot(1,2)))
    assert(state.last.use_policy==case.use_policy and state.last.count_display==case.count_display)
    slot.close()
end

-- Simulate another owner changing revision after the Lab policy reads but
-- before the controller performs its fresh read: expected revision must fail.
do
    local state,slot=fixture()
    local stale={snapshot=slot.snapshot,release=slot.release,replace=slot.replace}
    function stale.claim(item,options,expected_revision)
        assert(type(expected_revision)=="number")
        state.row.revision=state.row.revision+1
        return slot.claim(item,options,expected_revision)
    end
    local equipment=assert(new_equipment(stale,spec))
    failed(equipment.reconcile(snapshot(1,2)))
    assert(state.writes==0 and state.row.item==nil and state.row.reservation==nil)
    slot.close()
end

print("PASS magic equipment reconciliation")
