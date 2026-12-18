-- Offline contract test: all equipment and checkpoint state belongs to this fake host.
dluma={hud={},_source_fingerprint=function() return 7 end}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std

local function copy(value)
  if type(value)~='table' then return value end
  local result={}
  for key,item in pairs(value) do result[key]=copy(item) end
  return result
end

local function fixture()
  local state={slot={session='session-a',revision=1,
    item={id='stock',instance_id='original',quantity=3},reservation=nil},writes=0,reads=0}
  local adapter={}
  function adapter.read_secondary_slot(slot)
    assert(slot==4)
    state.reads=(state.reads or 0)+1
    state.reads=state.reads+1
    if state.read_error then return nil,{code='read_failed'} end
    return copy(state.slot)
  end
  function adapter.apply_secondary_slot(slot,session,revision,request)
    assert(slot==4 and session==state.slot.session and revision==state.slot.revision)
    if state.on_apply then state.on_apply() end
    if state.write_error then return nil,{code='write_failed'} end
    state.writes=state.writes+1
    state.last=copy(request)
    if request.kind=='claim' then
      state.displaced=copy(state.slot.item)
      state.slot.item={id=request.item_id,instance_id='owned-item',quantity=1}
      state.slot.reservation={id='owned-reservation',owned=true,
        displaced_instance_id=state.displaced and state.displaced.instance_id,
        use_policy=request.use_policy,count_display=request.count_display}
    elseif request.kind=='replace' then
      state.slot.item.id=request.item_id
    elseif request.kind=='release' then
      state.slot.item=copy(state.displaced)
      state.slot.reservation=nil
    elseif request.kind=='restore' then
      assert(request.checkpoint~=nil)
      if state.acknowledge_without_restore then return true end
      local retry_sequence=state.slot.retry_sequence
      state.slot=copy(assert(state.saved_checkpoint))
      state.slot.restored_checkpoint=request.checkpoint
      state.slot.retry_sequence=retry_sequence
    else error('unexpected request kind') end
    state.slot.revision=revision+1
    if state.after_apply then state.after_apply(request.kind) end
    return true
  end
  local controller=assert(std.new_secondary_slot_controller(adapter,4))
  return state,controller
end

local function failed(value,problem)
  assert(value==nil and type(problem)=='table' and type(problem.code)=='string')
end

-- Conditional writes reject invalid revisions before reading and stale
-- revisions before changing a newer item, including otherwise-idempotent calls.
do
  local state,slot=fixture()
  local function error_code(expected,value,problem)
    failed(value,problem)
    assert(problem.code==expected,problem.code)
  end
  for _,invalid in ipairs({'1',-1,1.5,math.huge,0/0,{}}) do
    local reads=state.reads
    error_code('invalid_secondary_slot_revision',slot.claim('ward-one',{},invalid))
    error_code('invalid_secondary_slot_revision',slot.replace('ward-two',invalid))
    error_code('invalid_secondary_slot_revision',slot.release(invalid))
    assert(state.reads==reads and state.writes==0)
  end
  assert(slot.claim('ward-one',{},1))
  assert(state.slot.revision==2 and state.writes==1)
  error_code('secondary_slot_revision_changed',slot.claim('ward-one',{},1))
  error_code('secondary_slot_revision_changed',slot.replace('ward-two',1))
  error_code('secondary_slot_revision_changed',slot.release(1))
  assert(state.writes==1 and state.slot.item.id=='ward-one'
    and state.slot.item.instance_id=='owned-item' and state.displaced.instance_id=='original')
  assert(slot.replace('ward-two',2))
  assert(state.slot.revision==3 and state.writes==2)
  error_code('secondary_slot_revision_changed',slot.replace('ward-two',2))
  error_code('secondary_slot_revision_changed',slot.release(2))
  assert(state.writes==2 and state.slot.item.id=='ward-two'
    and state.displaced.instance_id=='original')
  assert(slot.release(3))
  assert(state.slot.revision==4 and state.writes==3 and state.slot.item.instance_id=='original')
  error_code('secondary_slot_revision_changed',slot.release(3))
  assert(state.writes==3 and state.slot.item.id=='stock' and state.slot.item.quantity==3)
  assert(slot.close())
end

-- Authored checkpoint identity must match the adapter before capture.
do
  local state,slot=fixture()
  state.slot.checkpoint='MagicRespawnCheckpoint'
  local token=assert(slot.capture_checkpoint('MagicRespawnCheckpoint'))
  local reads=state.reads
  for _,invalid in ipairs({'',string.rep('x',129),'bad\ncheckpoint',false,1}) do
    failed(slot.capture_checkpoint(invalid))
    assert(state.reads==reads and state.writes==0)
  end
  failed(slot.capture_checkpoint('OtherCheckpoint'))
  assert(state.writes==0 and slot.capture_checkpoint('MagicRespawnCheckpoint')==token)
  state.slot.restored_checkpoint='MagicRespawnCheckpoint';state.slot.retry_sequence=1
  failed(slot.restore_checkpoint({}))
  assert(slot.restore_checkpoint(token) and state.writes==0)
  slot.close()
end

-- An explicit sequence pins restore and verification to one observed Retry.
do
  local state,slot=fixture()
  state.slot.checkpoint='MagicRespawnCheckpoint'
  local token=assert(slot.capture_checkpoint('MagicRespawnCheckpoint'))
  state.slot.restored_checkpoint='MagicRespawnCheckpoint';state.slot.retry_sequence=2
  local reads=state.reads
  for _,invalid in ipairs({0,-1,1.5,'2',false,9007199254740992}) do
    local value,problem=slot.restore_checkpoint(token,invalid)
    failed(value,problem); assert(problem.code=='invalid_secondary_slot_retry_sequence')
    value,problem=slot.verify_restored_checkpoint(token,invalid)
    failed(value,problem); assert(problem.code=='invalid_secondary_slot_retry_sequence')
    assert(state.reads==reads and state.writes==0)
  end
  local value,problem=slot.restore_checkpoint(token,1)
  failed(value,problem); assert(problem.code=='secondary_slot_retry_sequence_changed' and state.writes==0)
  assert(slot.restore_checkpoint(token,2))
  value,problem=slot.verify_restored_checkpoint(token,1)
  failed(value,problem); assert(problem.code=='secondary_slot_retry_sequence_changed' and state.writes==0)
  local verified=assert(slot.verify_restored_checkpoint(token,2))
  assert(verified.retry_sequence==2 and state.writes==0)
  state.slot.retry_sequence=3
  assert(slot.restore_checkpoint(token))
  assert(slot.verify_restored_checkpoint(token).retry_sequence==3)
  slot.close()
end

-- A later claimant cannot be overwritten by a stale conditional claim.
do
  local state,slot=fixture()
  local observed=assert(slot.snapshot()).revision
  state.slot.revision=observed+1
  state.slot.item={id='foreign',instance_id='later-item',quantity=4}
  state.slot.reservation={id='later-claim',owned=false,use_policy='stock',count_display='stock'}
  local value,problem=slot.claim('ward-one',{},observed)
  failed(value,problem)
  assert(problem.code=='secondary_slot_revision_changed' and state.writes==0
    and state.slot.item.instance_id=='later-item' and state.slot.reservation.id=='later-claim')
  assert(slot.close())
end

-- A claim preserves the exact preexisting instance; a no-op is not a write.
do
  local state,slot=fixture()
  local before=assert(slot.snapshot())
  before.item.quantity=999
  assert(slot.snapshot().item.quantity==3)
  assert(slot.claim('ward-one',{use_policy='unlimited',count_display='hidden'}))
  assert(state.last.kind=='claim' and state.last.item_id=='ward-one')
  assert(state.last.use_policy=='unlimited' and state.last.count_display=='hidden')
  assert(state.displaced.id=='stock' and state.displaced.instance_id=='original' and state.displaced.quantity==3)
  assert(slot.claim('ward-one',{use_policy='unlimited',count_display='hidden'}))
  assert(state.writes==1)
  assert(slot.replace('ward-two'))
  assert(state.last.kind=='replace' and state.slot.item.id=='ward-two')
  assert(slot.replace('ward-two') and state.writes==2)
  assert(slot.release())
  assert(state.last.kind=='release' and state.slot.item.id=='stock'
    and state.slot.item.instance_id=='original' and state.slot.item.quantity==3)
  assert(slot.release() and state.writes==3)
  slot.close()
  failed(slot.snapshot())
end

-- An acknowledgement cannot substitute for a reservation or exact item custody.
for _,kind in ipairs({'claim','replace','release'}) do
  local state,slot=fixture()
  if kind~='claim' then assert(slot.claim('ward-one')) end
  state.after_apply=function(applied)
    assert(applied==kind)
    if applied=='claim' then
      state.slot.reservation.displaced_instance_id='another-original'
    elseif applied=='replace' then
      state.slot.reservation.id='different-reservation'
    else
      -- Same stock definition and count, but a different instance.
      state.slot.item.instance_id='copy-of-original'
    end
  end
  local value,problem
  if kind=='claim' then value,problem=slot.claim('ward-one')
  elseif kind=='replace' then value,problem=slot.replace('ward-two')
  else value,problem=slot.release() end
  failed(value,problem)
  assert(problem.code=='secondary_slot_mutation_unverified')
  assert(state.writes==(kind=='claim' and 1 or 2))
  slot.close()
end

-- Foreign reservations and read/write failure cannot cause mutation.
do
  local state,slot=fixture()
  state.slot.reservation={id='foreign',owned=false,use_policy='unlimited',count_display='hidden'}
  failed(slot.claim('ward-one'))
  failed(slot.replace('ward-two'))
  failed(slot.release())
  assert(state.writes==0)
  state.slot.reservation=nil
  state.read_error=true
  failed(slot.claim('ward-one'))
  assert(state.writes==0)
  state.read_error=false; state.write_error=true
  failed(slot.claim('ward-one'))
  assert(state.writes==0 and state.slot.item.instance_id=='original')
  slot.close()
end

-- A controller cannot silently migrate to a different live session.
do
  local state,slot=fixture()
  assert(slot.snapshot())
  state.slot.session='session-b'
  failed(slot.claim('ward-one'))
  failed(slot.release())
  assert(state.writes==0)
  slot.close()
end

-- A host-confirmed checkpoint restores the captured tier through one CAS.
do
  local state,slot=fixture()
  assert(slot.claim('ward-one',{use_policy='unlimited',count_display='hidden'}))
  state.slot.checkpoint='checkpoint-one'
  state.saved_checkpoint=copy(state.slot)
  local first=assert(slot.capture_checkpoint())
  assert(slot.capture_checkpoint()==first)
  assert(slot.replace('ward-two'))
  local changed,changed_error=slot.capture_checkpoint()
  failed(changed,changed_error)
  assert(changed_error.code=='secondary_slot_checkpoint_changed')
  failed(slot.restore_checkpoint(first)) -- No host restore receipt yet.
  assert(state.writes==2 and state.slot.item.id=='ward-two')
  state.slot.restored_checkpoint='unrelated'
  state.slot.retry_sequence=1
  failed(slot.restore_checkpoint(first))
  assert(state.writes==2)
  state.slot.restored_checkpoint='checkpoint-one'
  assert(slot.restore_checkpoint(first))
  assert(state.writes==3 and state.last.kind=='restore'
    and state.last.checkpoint=='checkpoint-one' and state.slot.item.id=='ward-one')
  assert(state.slot.reservation.displaced_instance_id=='original')
  assert(slot.restore_checkpoint(first) and state.writes==3)
  assert(slot.replace('ward-two') and state.writes==4)
  assert(slot.restore_checkpoint(first) and state.writes==4 and state.slot.item.id=='ward-two')
  state.slot.retry_sequence=2
  assert(slot.restore_checkpoint(first) and state.writes==5 and state.slot.item.id=='ward-one')
  state.slot.retry_sequence=1
  failed(slot.restore_checkpoint(first))
  state.slot.checkpoint='checkpoint-two'
  local second=assert(slot.capture_checkpoint())
  assert(second~=first)
  failed(slot.restore_checkpoint(first))
  failed(slot.restore_checkpoint({}))
  assert(state.writes==5)
  slot.close()
end

-- A host acknowledgement must match the live slot before the receipt is consumed.
do
  local state,slot=fixture()
  assert(slot.claim('ward-one',{use_policy='unlimited',count_display='hidden'}))
  state.slot.checkpoint='checkpoint-one'
  state.saved_checkpoint=copy(state.slot)
  local token=assert(slot.capture_checkpoint())
  assert(slot.replace('ward-two'))
  state.slot.restored_checkpoint='checkpoint-one'
  state.slot.retry_sequence=1
  state.acknowledge_without_restore=true

  local value,problem=slot.restore_checkpoint(token,1)
  failed(value,problem)
  assert(problem.code=='secondary_slot_checkpoint_unverified' and state.slot.item.id=='ward-two')
  failed(slot.verify_restored_checkpoint(token,1))

  state.acknowledge_without_restore=false
  assert(slot.restore_checkpoint(token,1))
  local restored=assert(slot.verify_restored_checkpoint(token,1))
  assert(restored.item.id=='ward-one' and restored.item.instance_id=='owned-item'
    and restored.item.quantity==1 and restored.reservation.displaced_instance_id=='original')
  assert(state.writes==4)
  assert(slot.restore_checkpoint(token,1) and state.writes==4)
  slot.close()
end

-- A foreign reservation or a different ordinary instance cannot be replaced
-- by checkpoint reconciliation even with a matching host receipt.
for _,case in ipairs({'foreign','other_instance','missing_displaced','other_lineage','stale_session'}) do
  local state,slot=fixture()
  assert(slot.claim('ward-one',{use_policy='unlimited',count_display='hidden'}))
  state.slot.checkpoint='checkpoint-one'
  local token=assert(slot.capture_checkpoint())
  state.slot.restored_checkpoint='checkpoint-one'
  state.slot.retry_sequence=1
  if case=='foreign' then
    state.slot.reservation={id='foreign',owned=false,use_policy='unlimited',count_display='hidden'}
  elseif case=='other_instance' then
    state.slot.reservation=nil
    state.slot.item={id='stock',instance_id='other',quantity=3}
  elseif case=='missing_displaced' then
    state.slot.reservation=nil
    state.slot.item=nil
  elseif case=='other_lineage' then
    state.slot.reservation.id='different-reservation'
  else
    state.slot.session='session-b'
  end
  failed(slot.restore_checkpoint(token))
  assert(state.writes==1)
  slot.close()
end

-- A captured unreserved item cannot replace an owned reservation with a
-- different displaced instance, even with the correct Retry receipt.
do
  local state,slot=fixture()
  state.slot.checkpoint='checkpoint-stock'
  local token=assert(slot.capture_checkpoint())
  assert(slot.claim('ward-one'))
  state.slot.reservation.displaced_instance_id='other'
  state.slot.restored_checkpoint='checkpoint-stock'
  state.slot.retry_sequence=1
  failed(slot.restore_checkpoint(token))
  assert(state.writes==1)
  slot.close()
end

-- A captured originally empty slot cannot displace an unrelated new item.
do
  local state,slot=fixture()
  state.slot.item=nil
  assert(slot.claim('ward-one'))
  state.slot.checkpoint='checkpoint-empty'
  local token=assert(slot.capture_checkpoint())
  state.slot.reservation=nil
  state.slot.item={id='stock',instance_id='unexpected',quantity=1}
  state.slot.restored_checkpoint='checkpoint-empty'
  state.slot.retry_sequence=1
  failed(slot.restore_checkpoint(token))
  assert(state.writes==1)
  slot.close()
end

-- Callback reentry must be denied rather than invoking a second CAS.
do
  local state,slot=fixture()
  local inner,issue
  state.on_apply=function() inner,issue=slot.release() end
  assert(slot.claim('ward-one'))
  failed(inner,issue)
  assert(state.writes==1)
  slot.close()
end

print('PASS secondary slot controller')
