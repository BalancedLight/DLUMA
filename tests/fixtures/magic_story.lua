-- The harness supplies the production stdlib and the example module.
local records, fail_write = {}, false
local mock = {new_skill_registry=dluma.std.new_skill_registry}
function mock.progress_load(slot)
    local row = records[slot]
    if not row then return nil end
    return {version=row.version,checkpoint=row.checkpoint,data=row.data}
end
function mock.progress_save(slot,row)
    if fail_write then fail_write=false; return nil,{code="write_failed"} end
    records[slot]={version=row.version,checkpoint=row.checkpoint,data=row.data}
    return true
end
local deliveries, reveals, gates = {}, 0, 0
local function reveal(id)
    if not deliveries[id] then deliveries[id]=true; reveals=reveals+1 end
    return true
end
local function gate(id)
    if not deliveries[id] then deliveries[id]=true; gates=gates+1 end
    return true
end
local callbacks={on_reveal=reveal,on_ward_gate=gate}
local function open(slot) return assert(new_magic_story(mock,slot,callbacks)) end
local function expect_error(code,value,why)
    assert(value==nil and why and why.code==code,why and why.code or "unexpected success")
end

-- The same project-owned record follows A -> B -> A and a new session.
local story=open("slot-one")
assert(story.snapshot().skill.progression.level==1)
assert(story.signal() and story.signal())
local after=story.snapshot()
assert(reveals==1 and after.reveal==2 and after.skill.progression.level==2)
assert(after.skill.progression.xp==25 and after.skill.skills.points==1)
assert(story.close()) -- leave A
story=open("slot-one") -- enter B
assert(story.resume() and story.signal() and reveals==1 and story.snapshot().skill.progression.xp==25)
assert(story.unlock_ward() and story.unlock_ward() and gates==1)
after=story.snapshot()
assert(after.ward_gate==2 and after.skill.skills.ranks.ward==1 and after.skill.skills.points==0)
assert(story.close())
story=open("slot-one") -- return to A
assert(story.resume() and story.signal() and story.unlock_ward())
assert(reveals==1 and gates==1 and story.snapshot().skill.skills.ranks.ward==1
    and story.snapshot().skill.progression.xp==25)
assert(story.close())
story=open("slot-one") -- independent process represented by reconstruction
assert(story.resume() and story.snapshot().ward_gate==2 and story.snapshot().skill.progression.xp==25)
assert(reveals==1 and gates==1)
local invalid=records["slot-one"].data:gsub("^MST1\n22\n","MST1\n12\n",1)
records["invalid"]={version=1,checkpoint="magic-story-v1",data=invalid}
expect_error("magic_story_invalid_save",new_magic_story(mock,"invalid",callbacks))

-- Another slot has independent progression and event IDs.
local other=open("slot-two")
assert(other.snapshot().reveal==0 and other.snapshot().skill.skills.ranks.ward==nil)
assert(other.signal() and reveals==2 and other.snapshot().skill.skills.points==1)
assert(story.snapshot().skill.skills.ranks.ward==1 and gates==1)
fail_write=true
expect_error("write_failed",other.unlock_ward())
assert(gates==1 and other.snapshot().skill.skills.points==1 and not other.snapshot().skill.skills.ranks.ward)
assert(other.unlock_ward() and gates==2 and other.snapshot().skill.skills.points==0)
assert(other.close() and story.close())

-- Failed initial persistence changes neither the reward nor its callback.
local failed=open("failed")
fail_write=true
expect_error("write_failed",failed.signal())
assert(failed.snapshot().reveal==0 and failed.snapshot().skill.progression.level==1 and reveals==2)
assert(failed.signal() and reveals==3 and failed.snapshot().skill.skills.points==1)
assert(failed.close())

-- A delivery followed by failed acknowledgement reuses the same id on reload.
local attempts, effect_count, seen = 0, 0, {}
local uncertain=assert(new_magic_story(mock,"retry",{
    on_reveal=function(id)
        attempts=attempts+1
        if not seen[id] then seen[id]=true; effect_count=effect_count+1 end
        fail_write=true
        return true
    end,
    on_ward_gate=gate,
}))
expect_error("write_failed",uncertain.signal())
assert(uncertain.snapshot().reveal==1 and uncertain.snapshot().skill.skills.points==1
    and uncertain.snapshot().skill.progression.xp==25)
assert(uncertain.close())
uncertain=assert(new_magic_story(mock,"retry",{
    on_reveal=function(id)
        attempts=attempts+1
        if not seen[id] then seen[id]=true; effect_count=effect_count+1 end
        return true
    end,
    on_ward_gate=gate,
}))
assert(uncertain.resume() and uncertain.snapshot().reveal==2)
assert(attempts==2 and effect_count==1 and uncertain.snapshot().skill.skills.points==1
    and uncertain.snapshot().skill.progression.xp==25)
assert(uncertain.close())

-- A second stale handle cannot replace a newer record.
local first, stale=open("concurrent"),open("concurrent")
assert(first.signal())
expect_error("magic_story_stale",stale.signal())
assert(stale.snapshot().reveal==0)
assert(first.close() and stale.close())

-- The rank adapter reports a committed purchase once, even when delivery is
-- still awaiting the authored quest. A second purchase cannot spend again.
local pending_calls=0
local pending=assert(new_magic_story(mock,"rank-pending",{
    on_reveal=function() return true end,
    on_ward_gate=function() pending_calls=pending_calls+1; return false end,
}))
local provider=assert(pending.rank_provider())
assert(provider.snapshot().skills.points==0)
expect_error("magic_story_reveal_pending",provider.preview_unlock("ward"))
assert(pending.signal())
assert(provider.describe_tree() and provider.preview_unlock("ward"))
assert(provider.unlock("ward"))
assert(pending_calls==1 and pending.snapshot().ward_gate==1
    and provider.snapshot().skills.ranks.ward==1 and provider.snapshot().skills.points==0)
local duplicate, duplicate_error=provider.unlock("ward")
assert(not duplicate and duplicate_error and pending_calls==1
    and provider.snapshot().skills.points==0)
assert(pending.close())

-- One notification per public committed operation, including a partial
-- delivery failure. Reads see the committed handle; mutation is guarded.
local watched, events, listener_mode, ward_allowed = nil, {}, 'normal', false
watched=assert(new_magic_story(mock,'notifications',{
    on_reveal=function() return true end,
    on_ward_gate=function() return ward_allowed end,
    on_change=function(event)
        local state=assert(watched.snapshot())
        local changed, why=watched.signal()
        assert(changed==nil and why.code=='magic_story_busy')
        events[#events+1]={kind=event.kind,revision=event.revision,state=state}
        if listener_mode=='throw' then error('fixture listener error') end
        if listener_mode=='yield' then coroutine.yield() end
    end,
}))
local retry_provider=assert(watched.retry_provider())
local initial=assert(retry_provider.snapshot())
assert(watched.signal() and #events==1 and events[1].kind=='signal' and events[1].revision==2
    and events[1].state.reveal==2 and events[1].state.skill.skills.points==1)
assert(watched.signal() and #events==1)
local projected=assert(assert(watched.rank_provider()).preview_unlock('ward'))
assert(projected.revision==2)
expect_error('magic_story_delivery_failed',watched.unlock_ward())
assert(#events==2 and events[2].kind=='unlock' and events[2].revision==3
    and events[2].state.ward_gate==1 and events[2].state.skill.skills.ranks.ward==1)
expect_error('magic_story_delivery_failed',watched.resume())
assert(#events==2)
ward_allowed=true; listener_mode='throw'
assert(watched.resume() and #events==3 and events[3].kind=='resume'
    and events[3].revision==4 and events[3].state.ward_gate==2)
local prior_token=assert(watched.ward_delivery_token(2))
local current=assert(retry_provider.snapshot())
listener_mode='yield'
assert(retry_provider.restore(current.revision,initial.data,
    {session='session',checkpoint='checkpoint',retry_sequence=1}))
assert(#events==4 and events[4].kind=='restore' and events[4].revision==5
    and events[4].state.reveal==0 and events[4].state.skill.skills.ranks.ward==nil)
assert(watched.ward_delivery_token(2)==nil and prior_token~=nil)
assert(watched.close())

-- A failed initial write emits no notification.
local failed_events=0
local watched_failure=assert(new_magic_story(mock,'notification-failure',{
    on_reveal=function() return true end,on_ward_gate=function() return true end,
    on_change=function() failed_events=failed_events+1 end,
}))
fail_write=true
expect_error('write_failed',watched_failure.signal())
assert(failed_events==0 and watched_failure.snapshot().reveal==0)
assert(watched_failure.close())
if type(print)=='function' then print('PASS project Magic story') end
