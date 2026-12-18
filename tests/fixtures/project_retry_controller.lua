-- Offline integration: production skill serialization and slot controller,
-- with a fake atomic inventory and progression backend.
dluma={hud={},_source_fingerprint=function() return 7 end}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
local function copy(value)
  if type(value)~='table' then return value end
  local result={}
  for key,item in pairs(value) do result[key]=copy(item) end
  return result
end
local function failed(value,problem)
  assert(value==nil and type(problem)=='table' and type(problem.code)=='string')
end

local function fixture(unreserved)
  local skills=std.new_skill_registry()
  local skill=assert(skills.register({id='fixture:magic',label='Magic',skills={
    {id='ward',label='Ward',max_rank=2}
  }},{100},{points=2}))
  assert(skill.unlock('ward'))
  local before=assert(skill.save())
  assert(skill.unlock('ward'))
  local after=assert(skill.save())
  assert(before~=after)
  local state={slot={session='session-a',revision=1,checkpoint='checkpoint-a',
    item={id='ward-one',instance_id='owned-instance',quantity=1},
    reservation={id='reservation-a',owned=true,displaced_instance_id='stock-instance',
      use_policy='unlimited',count_display='hidden'}},
    progression={revision=1,data=before},slot_writes=0,progress_writes=0}
  if unreserved then
    state.slot.item={id='stock',instance_id='stock-instance',quantity=3}
    state.slot.reservation=nil
  end
  state.checkpoint=copy(state.slot)
  local adapter={}
  function adapter.read_secondary_slot(index)
    assert(index==4)
    state.reads=(state.reads or 0)+1
    if state.read_error then return nil,{code='read_failed'} end
    return copy(state.slot)
  end
  function adapter.apply_secondary_slot(index,session,revision,request)
    assert(index==4 and session==state.slot.session and revision==state.slot.revision)
    if state.slot_error then return nil,{code='slot_write_failed'} end
    if request.kind=='replace' then
      state.slot.item.id=request.item_id
      state.slot.revision=revision+1
      state.slot_writes=state.slot_writes+1
      return true
    end
    assert(request.kind=='restore' and request.checkpoint=='checkpoint-a')
    local receipt_key=session..':'..request.checkpoint..':'..request.retry_sequence
    if state.consumed_receipt==receipt_key then return true end
    local receipt,sequence=state.slot.restored_checkpoint,state.slot.retry_sequence
    state.slot=copy(state.checkpoint)
    state.slot.revision=revision+1
    state.slot.restored_checkpoint,state.slot.retry_sequence=receipt,sequence
    state.slot_writes=state.slot_writes+1
    state.consumed_receipt=receipt_key
    if state.slot_lost_reply then return nil,{code='slot_reply_lost'} end
    return true
  end
  local slot=assert(std.new_secondary_slot_controller(adapter,4))
  local progress={}
  function progress.snapshot()
    if state.progress_read_error then return nil,{code='progress_read_failed'} end
    if state.on_progress_read then state.on_progress_read() end
    return copy(state.progression)
  end
  function progress.restore(revision,data,context)
    assert(revision==state.progression.revision)
    if unreserved then
      assert(state.slot.item.id=='stock' and state.slot.item.instance_id=='stock-instance'
        and state.slot.item.quantity==3 and state.slot.reservation==nil)
    else assert((state.interleaved or state.slot.item.id=='ward-one') and state.slot.reservation.owned) end
    assert(type(context)=='table' and context.session=='session-a'
      and context.checkpoint=='checkpoint-a' and context.retry_sequence==state.slot.retry_sequence)
    if state.progress_error then return nil,{code='progress_write_failed'} end
    state.progression={revision=revision+1,data=data}
    state.progress_writes=state.progress_writes+1
    if state.lost_reply then return nil,{code='reply_lost'} end
    return true
  end
  local retry=assert(std.new_project_retry_controller(slot,progress))
  local token=assert(retry.capture_checkpoint())
  local function advance()
    state.slot.item.id='ward-two'; state.slot.revision=state.slot.revision+1
    state.progression={revision=state.progression.revision+1,data=after}
    state.slot.restored_checkpoint='checkpoint-a'; state.slot.retry_sequence=1
  end
  return state,retry,token,advance,slot,skills,before,after
end

-- The exact caller-authorized Retry sequence must remain current until the
-- lower inventory controller checks it, before either store is changed.
do
  local state,retry,token,advance,slot,skills,before,after=fixture()
  advance()
  local original_progress=copy(state.progression)
  local original_item=copy(state.slot.item)
  local reads=state.reads
  for _,invalid in ipairs({0,-1,1.5,'1',math.huge,0/0,{}}) do
    failed(retry.restore_checkpoint(token,invalid))
    assert(state.reads==reads and state.slot_writes==0 and state.progress_writes==0)
  end
  local value,problem=retry.restore_checkpoint(token,2)
  failed(value,problem)
  assert(problem.code=='project_retry_sequence_changed'
    and state.slot_writes==0 and state.progress_writes==0)
  local interleaved=false
  state.on_progress_read=function()
    if not interleaved then
      interleaved=true
      state.slot.retry_sequence=2
      state.slot.revision=state.slot.revision+1
    end
  end
  value,problem=retry.restore_checkpoint(token,1)
  failed(value,problem)
  assert(interleaved and problem.code=='secondary_slot_retry_sequence_changed')
  assert(state.slot_writes==0 and state.progress_writes==0
    and state.slot.item.id==original_item.id and state.slot.item.instance_id==original_item.instance_id
    and state.progression.revision==original_progress.revision and state.progression.data==after)
  state.on_progress_read=nil
  assert(retry.restore_checkpoint(token,2))
  assert(state.slot_writes==1 and state.progress_writes==1 and state.progression.data==before)
  assert(retry.restore_checkpoint(token,2))
  assert(state.slot_writes==1 and state.progress_writes==1)
  retry.close(); slot.close(); skills.close()
end

-- A legitimate slot replacement after verification must stop progression
-- before its CAS, even though the earlier slot verification succeeded.
do
  local state,retry,token,advance,slot,skills,_,after=fixture()
  advance()
  local saved_progress=copy(state.progression)
  local interleaved=false
  state.on_progress_read=function()
    if state.slot_writes==1 and not interleaved then
      interleaved=true
      assert(slot.replace('later-item'))
      state.interleaved=true
    end
  end
  local result,problem=retry.restore_checkpoint(token)
  failed(result,problem)
  assert(interleaved and problem.code=='project_retry_slot_changed')
  assert(state.slot_writes==2 and state.slot.item.id=='later-item'
    and state.slot.item.instance_id=='owned-instance' and state.slot.reservation.id=='reservation-a')
  assert(state.progress_writes==0 and state.progression.revision==saved_progress.revision
    and state.progression.data==saved_progress.data and state.progression.data==after)
  local decoded=std.new_skill_registry()
  local rank=assert(decoded.register({id='fixture:magic',label='Magic',skills={
    {id='ward',label='Ward',max_rank=2}
  }},{100},{saved=state.progression.data}))
  local snapshot=assert(rank.snapshot())
  assert(snapshot.skills.ranks.ward==2 and snapshot.skills.points==0)
  decoded.close(); retry.close(); slot.close(); skills.close()
end

-- The caller can anchor capture to an exact authored checkpoint identity.
-- Bad identities are rejected without a read, and a mismatched observation
-- cannot replace an already captured checkpoint token.
do
  local state,retry,token,advance,slot,skills,before=fixture()
  local reads=state.reads
  for _,invalid in ipairs({'',string.rep('x',129),'bad\ncheckpoint',false,1}) do
    failed(retry.capture_checkpoint(invalid))
    assert(state.reads==reads and state.slot_writes==0 and state.progress_writes==0)
  end
  assert(retry.capture_checkpoint('checkpoint-a')==token)
  local new_token,issue=retry.capture_checkpoint('MagicRespawnCheckpoint')
  failed(new_token,issue)
  assert(state.slot_writes==0 and state.progress_writes==0)
  advance()
  failed(retry.restore_checkpoint({}))
  assert(retry.restore_checkpoint(token) and state.progression.data==before)
  state.slot.retry_sequence=2
  assert(retry.restore_checkpoint(token))
  state.slot.retry_sequence=1
  failed(retry.restore_checkpoint(token))
  retry.close(); slot.close(); skills.close()
end

-- Host-confirmed retry restores the exact equipment first, then the saved
-- serialized skill data. A repeated receipt never rolls back later changes.
do
  local state,retry,token,advance,slot,skills,before,after=fixture()
  advance()
  assert(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==1 and state.slot.item.id=='ward-one')
  assert(state.progression.data==before)
  state.slot.item.id='ward-two'; state.slot.revision=state.slot.revision+1
  state.progression={revision=state.progression.revision+1,data=after}
  assert(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==1 and state.progression.data==after)
  state.slot.retry_sequence=2
  assert(retry.restore_checkpoint(token))
  assert(state.slot_writes==2 and state.progress_writes==2 and state.progression.data==before)
  state.slot.retry_sequence=1
  failed(retry.restore_checkpoint(token))
  retry.close(); slot.close(); skills.close()
end

-- Native slot failure blocks progression, then an explicit retry completes.
do
  local state,retry,token,advance,slot,skills,before=fixture()
  advance(); state.slot_error=true
  failed(retry.restore_checkpoint(token))
  assert(state.slot_writes==0 and state.progress_writes==0)
  state.slot_error=false
  assert(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==1 and state.progression.data==before)
  retry.close(); slot.close(); skills.close()
end

-- A committed slot transaction may lose its reply. The next request reads
-- the confirmed state and completes progression without a duplicate write.
do
  local state,retry,token,advance,slot,skills,before=fixture()
  advance(); state.slot_lost_reply=true
  failed(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==0 and state.slot.item.id=='ward-one')
  state.slot_lost_reply=false
  assert(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==1 and state.progression.data==before)
  retry.close(); slot.close(); skills.close()
end

-- If the owned item changes after the uncertain reply, the idempotent backend
-- does not replay the consumed transaction and the fresh verification fails.
do
  local state,retry,token,advance,slot,skills=fixture()
  advance(); state.slot_lost_reply=true
  failed(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==0)
  state.slot_lost_reply=false
  state.slot.item.id='ward-two'; state.slot.revision=state.slot.revision+1
  failed(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==0 and state.slot.item.id=='ward-two')
  retry.close(); slot.close(); skills.close()
end

-- Progression rejection leaves the completed equipment restore in place;
-- the same receipt may explicitly resume without another inventory mutation.
for _,lost in ipairs({false,true}) do
  local state,retry,token,advance,slot,skills,before=fixture()
  advance()
  if lost then state.lost_reply=true else state.progress_error=true end
  failed(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==(lost and 1 or 0))
  state.progress_error=false; state.lost_reply=false
  assert(retry.restore_checkpoint(token))
  assert(state.slot_writes==1 and state.progress_writes==1 and state.progression.data==before)
  retry.close(); slot.close(); skills.close()
end

-- Changed slot or changed non-target projection after partial restore must not
-- be overwritten by a stale explicit resume.
for _,change in ipairs({'slot','progression'}) do
  local state,retry,token,advance,slot,skills=fixture()
  advance(); state.progress_error=true
  failed(retry.restore_checkpoint(token)); assert(state.slot_writes==1)
  state.progress_error=false
  if change=='slot' then state.slot.revision=state.slot.revision+1
  else state.progression={revision=state.progression.revision+1,data='other-progress'} end
  local ok,problem=retry.restore_checkpoint(token)
  failed(ok,problem)
  if change=='slot' then assert(problem.code=='project_retry_slot_changed')
  else assert(problem.code=='project_retry_progression_changed') end
  assert(state.slot_writes==1 and state.progress_writes==0)
  retry.close(); slot.close(); skills.close()
end

-- No matching receipt, foreign ownership, or invalid token may write either store.
for _,case in ipairs({'no_receipt','wrong_receipt','foreign','stale_session','forged','read_error'}) do
  local state,retry,token,advance,slot,skills=fixture()
  advance()
  if case=='no_receipt' then state.slot.restored_checkpoint=nil; state.slot.retry_sequence=nil
  elseif case=='wrong_receipt' then state.slot.restored_checkpoint='checkpoint-other'
  elseif case=='foreign' then state.slot.reservation.owned=false
  elseif case=='stale_session' then state.slot.session='session-b'
  elseif case=='forged' then token={}
  else state.read_error=true end
  failed(retry.restore_checkpoint(token))
  assert(state.slot_writes==0 and state.progress_writes==0)
  retry.close(); slot.close(); skills.close()
end

-- A checkpoint of unreserved stock equipment can reconcile only when that
-- exact ordinary instance remains present; the controller never changes it.
for _,case in ipairs({'same','different','missing'}) do
  local state,retry,token,advance,slot,skills,before,after=fixture(true)
  state.progression={revision=2,data=after}
  state.slot.restored_checkpoint='checkpoint-a'; state.slot.retry_sequence=1
  if case=='different' then state.slot.item={id='stock',instance_id='other',quantity=3}
  elseif case=='missing' then state.slot.item=nil end
  if case=='same' then
    assert(retry.restore_checkpoint(token))
    assert(state.slot_writes==0 and state.progress_writes==1 and state.progression.data==before)
  else
    failed(retry.restore_checkpoint(token))
    assert(state.slot_writes==0 and state.progress_writes==0 and state.progression.data==after)
  end
  retry.close(); slot.close(); skills.close()
end

print('PASS project retry controller')
