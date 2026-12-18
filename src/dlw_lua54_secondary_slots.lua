-- Author-owned secondary slot reservations and checkpoint reconciliation.
local context=...
local exports={}
local error_of,finite=context.error_of,context.finite
local skill_plain_table,skill_call=context.skill_plain_table,context.skill_call

local function slot_error(code,message)
  return error_of(code,message,'std.secondary_slot')
end
local function identity(value)
  return type(value)=='string' and #value>0 and #value<=128 and not value:find('%c')
end
local function integer(value,minimum,maximum)
  return finite(value) and value>=minimum and value<=maximum and value%1==0
end
local function use_policy(value) return value=='stock' or value=='unlimited' end
local function count_display(value) return value=='stock' or value=='hidden' end

local function copy_slot(row)
  if not skill_plain_table(row) or not identity(row.session) or not integer(row.revision,0,9007199254740991)
      or (row.checkpoint~=nil and not identity(row.checkpoint))
      or (row.checkpoint_capture~=nil and (row.checkpoint==nil or not integer(row.checkpoint_capture,1,9007199254740991)))
      or (row.restored_capture~=nil and (row.restored_checkpoint==nil or not integer(row.restored_capture,1,9007199254740991)))
      or (row.restored_checkpoint~=nil and (not identity(row.restored_checkpoint)
        or not integer(row.retry_sequence,1,9007199254740991)))
      or (row.restored_checkpoint==nil and row.retry_sequence~=nil) then return nil end
  local result={session=row.session,revision=row.revision,checkpoint=row.checkpoint,
    restored_checkpoint=row.restored_checkpoint,retry_sequence=row.retry_sequence,
    checkpoint_capture=row.checkpoint_capture,restored_capture=row.restored_capture}
  local item=row.item
  if item~=nil then
    if not skill_plain_table(item) or not identity(item.id) or not identity(item.instance_id)
        or not integer(item.quantity,0,2147483647) then return nil end
    result.item={id=item.id,instance_id=item.instance_id,quantity=item.quantity}
  end
  local reservation=row.reservation
  if reservation~=nil then
    if not result.item or not skill_plain_table(reservation) or not identity(reservation.id)
        or type(reservation.owned)~='boolean' or not use_policy(reservation.use_policy)
        or not count_display(reservation.count_display)
        or (reservation.displaced_instance_id~=nil and not identity(reservation.displaced_instance_id)) then return nil end
    result.reservation={id=reservation.id,owned=reservation.owned,use_policy=reservation.use_policy,
      count_display=reservation.count_display,displaced_instance_id=reservation.displaced_instance_id}
  end
  return result
end

local function same_item(left,right)
  if not left or not right then return left==right end
  return left.id==right.id and left.instance_id==right.instance_id and left.quantity==right.quantity
end

local function same_reservation(left,right)
  if not left or not right then return left==right end
  return left.id==right.id and left.owned==right.owned
    and left.use_policy==right.use_policy and left.count_display==right.count_display
    and left.displaced_instance_id==right.displaced_instance_id
end

local function same_equipment(current,expected)
  return same_item(current.item,expected.item) and same_reservation(current.reservation,expected.reservation)
end

-- Policy over a caller-scoped, atomic inventory adapter. Lua holds no game item pointers.
function exports.new_secondary_slot_controller(adapter,slot)
  if not integer(slot,1,4) then return slot_error('invalid_secondary_slot','expected a secondary slot from 1 through 4') end
  if not skill_plain_table(adapter) or type(adapter.read_secondary_slot)~='function'
      or type(adapter.apply_secondary_slot)~='function' then
    return slot_error('unsupported_capability','a caller-scoped secondary inventory adapter is required')
  end
  local backend_read,backend_apply=adapter.read_secondary_slot,adapter.apply_secondary_slot
  local controller,session,checkpoint={},nil,nil
  local reconciled_retry=0
  local busy,closed=false,false

  local function available()
    if closed then return slot_error('secondary_slot_closed','the secondary slot controller is closed') end
    if busy then return slot_error('secondary_slot_busy','an inventory callback is already running') end
    return true
  end
  local function call(callback,...)
    busy=true
    local ok,result,problem=skill_call(callback,...)
    busy=false
    if not ok then return slot_error('secondary_slot_adapter_failed','the inventory adapter threw or yielded') end
    if result then return result end
    if skill_plain_table(problem) and identity(problem.code) then
      local detail=type(problem.message)=='string' and problem.message:sub(1,512) or 'the inventory adapter refused the operation'
      return error_of(problem.code,detail,'std.secondary_slot',nil,nil,problem.retryable==true)
    end
    return slot_error('secondary_slot_adapter_refused','the inventory adapter refused the operation')
  end
  local function read(expected_revision)
    local ok,issue=available()
    if not ok then return nil,issue end
    if expected_revision~=nil and not integer(expected_revision,0,9007199254740991) then
      return slot_error('invalid_secondary_slot_revision','expected a nonnegative slot snapshot revision')
    end
    local raw,problem=call(backend_read,slot)
    if not raw then return nil,problem end
    local row=copy_slot(raw)
    if not row then return slot_error('invalid_secondary_slot_state','expected a copied slot and inventory revision') end
    if session and row.session~=session then
      return slot_error('stale_secondary_slot_session','the slot belongs to a different loaded map session')
    end
    session=row.session
    if expected_revision~=nil and expected_revision~=row.revision then
      return slot_error('secondary_slot_revision_changed','the secondary slot changed; read it again before applying the action')
    end
    return row
  end
  local function apply(row,request)
    local result,issue=call(backend_apply,slot,row.session,row.revision,request)
    if not result then return nil,issue end
    if result~=true then
      return slot_error('invalid_secondary_slot_result','the adapter returned an unconfirmed transaction result')
    end
    return true
  end
  local function unverified_mutation(kind)
    return slot_error('secondary_slot_mutation_unverified','the observed slot does not confirm the inventory '..kind)
  end
  local function apply_and_observe(row,request)
    local ok,issue=apply(row,request)
    if not ok then return nil,issue end
    local observed
    observed,issue=read()
    if not observed then return nil,issue end
    if observed.revision<=row.revision then return unverified_mutation(request.kind) end
    return observed
  end
  local function conflict()
    return slot_error('secondary_slot_conflict','the current slot reservation does not match the requested owner and item')
  end
  function controller.snapshot() return read() end

  function controller.claim(item_id,options,expected_revision)
    if options==nil then options={} end
    if not identity(item_id) or not skill_plain_table(options) then
      return slot_error('invalid_secondary_slot_item','expected an authored item ID and optional policies')
    end
    for key in next,options do
      if key~='use_policy' and key~='count_display' then
        return slot_error('invalid_secondary_slot_policy','unknown secondary slot policy')
      end
    end
    local use,display=options.use_policy,options.count_display
    if use==nil then use='stock' end
    if display==nil then display='stock' end
    if not use_policy(use) or not count_display(display) then
      return slot_error('invalid_secondary_slot_policy','invalid secondary slot use or count policy')
    end
    local row,issue=read(expected_revision)
    if not row then return nil,issue end
    local reservation=row.reservation
    if reservation then
      if reservation.owned and row.item.id==item_id and reservation.use_policy==use
          and reservation.count_display==display then return true end
      return conflict()
    end
    local observed
    observed,issue=apply_and_observe(row,{kind='claim',item_id=item_id,use_policy=use,count_display=display})
    if not observed then return nil,issue end
    local displaced=row.item and row.item.instance_id
    reservation=observed.reservation
    if not reservation or not reservation.owned or observed.item.id~=item_id
        or reservation.use_policy~=use or reservation.count_display~=display
        or reservation.displaced_instance_id~=displaced or observed.item.instance_id==displaced then
      return unverified_mutation('claim')
    end
    return true
  end

  function controller.replace(item_id,expected_revision)
    if not identity(item_id) then return slot_error('invalid_secondary_slot_item','expected an authored replacement item ID') end
    local row,issue=read(expected_revision)
    if not row then return nil,issue end
    if not row.reservation or not row.reservation.owned then return conflict() end
    if row.item.id==item_id then return true end
    local observed
    observed,issue=apply_and_observe(row,{kind='replace',item_id=item_id,reservation_id=row.reservation.id,
      instance_id=row.item.instance_id})
    if not observed then return nil,issue end
    if not same_reservation(observed.reservation,row.reservation) or observed.item.id~=item_id
        or observed.item.instance_id==row.reservation.displaced_instance_id then
      return unverified_mutation('replace')
    end
    return true
  end

  function controller.release(expected_revision)
    local row,issue=read(expected_revision)
    if not row then return nil,issue end
    if not row.reservation then return true end
    if not row.reservation.owned then return conflict() end
    local observed
    observed,issue=apply_and_observe(row,{kind='release',reservation_id=row.reservation.id,instance_id=row.item.instance_id})
    if not observed then return nil,issue end
    if observed.reservation or (observed.item and observed.item.instance_id)~=row.reservation.displaced_instance_id then
      return unverified_mutation('release')
    end
    return true
  end

  function controller.capture_checkpoint(expected_checkpoint_id)
    if expected_checkpoint_id~=nil and not identity(expected_checkpoint_id) then
      return slot_error('invalid_secondary_slot_checkpoint_id','expected an authored checkpoint ID')
    end
    local row,issue=read()
    if not row then return nil,issue end
    if not row.checkpoint then
      return slot_error('secondary_slot_checkpoint_unavailable','the adapter did not confirm a captured checkpoint')
    end
    if expected_checkpoint_id~=nil and row.checkpoint~=expected_checkpoint_id then
      return slot_error('secondary_slot_checkpoint_mismatch','the captured slot checkpoint does not match the authored ID')
    end
    if row.reservation and not row.reservation.owned then return conflict() end
    if checkpoint and checkpoint.state.checkpoint==row.checkpoint and checkpoint.state.checkpoint_capture==row.checkpoint_capture then
      if not same_equipment(row,checkpoint.state) then
        return slot_error('secondary_slot_checkpoint_changed','a captured checkpoint identity described different equipment')
      end
      return checkpoint.token
    end
    checkpoint={token={},state=row}
    return checkpoint.token
  end

  local function current_retry(token,expected_sequence)
    local ok,problem=available()
    if not ok then return nil,problem end
    if expected_sequence~=nil and not integer(expected_sequence,1,9007199254740991) then
      return slot_error('invalid_secondary_slot_retry_sequence','expected a positive Retry sequence')
    end
    if not checkpoint or not rawequal(token,checkpoint.token) then
      return slot_error('invalid_secondary_slot_checkpoint','expected the controller\'s current checkpoint token')
    end
    local expected=checkpoint.state
    local row,issue=read()
    if not row then return nil,issue end
    if row.restored_checkpoint~=expected.checkpoint or row.restored_capture~=expected.checkpoint_capture then
      return slot_error('secondary_slot_checkpoint_unavailable','the adapter did not confirm Retry of this checkpoint')
    end
    if expected_sequence~=nil and row.retry_sequence~=expected_sequence then
      return slot_error('secondary_slot_retry_sequence_changed','the adapter no longer reports the requested Retry sequence')
    end
    if row.retry_sequence<reconciled_retry then
      return slot_error('stale_secondary_slot_retry','the Retry notification is older than one already reconciled')
    end
    return row,expected
  end

  local function verify_retry_equipment(row,expected)
    if not same_equipment(row,expected) then
      return slot_error('secondary_slot_checkpoint_unverified','the current owned equipment does not confirm the captured Retry state')
    end
    return row
  end

  function controller.restore_checkpoint(token,expected_sequence)
    local row,expected=current_retry(token,expected_sequence)
    if not row then return nil,expected end
    if row.retry_sequence==reconciled_retry then return true end
    if row.reservation and (not row.reservation.owned or (expected.reservation
        and (row.reservation.id~=expected.reservation.id
          or row.reservation.displaced_instance_id~=expected.reservation.displaced_instance_id))) then return conflict() end
    if not row.reservation and expected.reservation
        and (row.item and row.item.instance_id)~=expected.reservation.displaced_instance_id then return conflict() end
    if row.reservation and not expected.reservation
        and row.reservation.displaced_instance_id~=(expected.item and expected.item.instance_id) then return conflict() end
    if not row.reservation and not expected.reservation and not same_item(row.item,expected.item) then return conflict() end
    if not same_equipment(row,expected) then
      local applied,apply_issue=apply(row,{kind='restore',checkpoint=expected.checkpoint,retry_sequence=row.retry_sequence})
      if not applied then return nil,apply_issue end
      local observed,read_issue=current_retry(token,row.retry_sequence)
      if not observed then return nil,read_issue end
      local verified,verify_issue=verify_retry_equipment(observed,expected)
      if not verified then return nil,verify_issue end
    end
    reconciled_retry=row.retry_sequence
    return true
  end

  function controller.verify_restored_checkpoint(token,expected_sequence)
    local row,expected=current_retry(token,expected_sequence)
    if not row then return nil,expected end
    if row.retry_sequence~=reconciled_retry then
      return slot_error('secondary_slot_checkpoint_unverified','the current owned equipment does not confirm the captured Retry state')
    end
    return verify_retry_equipment(row,expected)
  end

  function controller.close()
    if closed then return true end
    local ok,issue=available()
    if not ok then return nil,issue end
    closed,checkpoint=true,nil
    backend_read,backend_apply=nil,nil
    return true
  end
  return controller
end

-- Coordinate two owner-scoped backends over one authoritative in-session Retry receipt.
function exports.new_project_retry_controller(slot,progression)
  local function failure(code,message)
    return error_of(code,message,'std.project_retry')
  end
  if not skill_plain_table(slot) or type(slot.snapshot)~='function'
      or type(slot.capture_checkpoint)~='function' or type(slot.restore_checkpoint)~='function'
      or type(slot.verify_restored_checkpoint)~='function' or not skill_plain_table(progression)
      or type(progression.snapshot)~='function' or type(progression.restore)~='function' then
    return failure('invalid_project_retry_adapters','expected a secondary slot controller and a progression adapter')
  end
  local read_slot,capture_slot,restore_slot,verify_slot=slot.snapshot,slot.capture_checkpoint,
    slot.restore_checkpoint,slot.verify_restored_checkpoint
  local read_progression,restore_progression=progression.snapshot,progression.restore
  local controller,captured,pending={},nil,nil
  local completed,busy,closed=0,false,false

  local function available()
    if closed then return failure('project_retry_closed','the project Retry controller is closed') end
    if busy then return failure('project_retry_busy','a project Retry callback is already running') end
    return true
  end
  local function call(callback,...)
    busy=true
    local ok,result,issue=skill_call(callback,...)
    busy=false
    if not ok then return failure('project_retry_callback_failed','a project Retry callback failed or yielded') end
    if result then return result end
    if skill_plain_table(issue) and identity(issue.code) then return nil,issue end
    return failure('project_retry_refused','a project Retry callback refused the operation')
  end
  local function snapshot()
    local state,issue=call(read_progression)
    if not state then return nil,issue end
    if not skill_plain_table(state) or not integer(state.revision,0,9007199254740991)
        or type(state.data)~='string' or #state.data==0 or #state.data>4096 then
      return failure('invalid_project_retry_state','expected a progression revision and encoded state')
    end
    return {revision=state.revision,data=state.data}
  end
  local function same_progression(left,right)
    return left.revision==right.revision and left.data==right.data
  end
  local function is_slot_state(value)
    return skill_plain_table(value) and identity(value.session) and integer(value.revision,0,9007199254740991)
  end

  function controller.capture_checkpoint(expected_checkpoint_id)
    local ok,issue=available()
    if not ok then return nil,issue end
    if expected_checkpoint_id~=nil and not identity(expected_checkpoint_id) then
      return failure('invalid_project_retry_checkpoint_id','expected an authored checkpoint ID')
    end
    local before,read_issue=call(read_slot)
    if not before then return nil,read_issue end
    if not is_slot_state(before) or not identity(before.checkpoint) then
      return failure('project_retry_checkpoint_unavailable','the slot adapter did not confirm a captured checkpoint')
    end
    if expected_checkpoint_id~=nil and before.checkpoint~=expected_checkpoint_id then
      return failure('project_retry_checkpoint_mismatch','the captured slot checkpoint does not match the authored ID')
    end
    local state,state_issue=snapshot()
    if not state then return nil,state_issue end
    local token,slot_issue=call(capture_slot,before.checkpoint)
    if not token then return nil,slot_issue end
    if captured and captured.slot_token~=token then captured,pending=nil,nil end
    local after,after_issue=call(read_slot)
    if not after then return nil,after_issue end
    local final,final_issue=snapshot()
    if not final then return nil,final_issue end
    if not is_slot_state(after) or after.session~=before.session or after.revision~=before.revision
        or after.checkpoint~=before.checkpoint or after.checkpoint_capture~=before.checkpoint_capture or not same_progression(state,final) then
      return failure('project_retry_checkpoint_changed','equipment or progression changed during checkpoint capture')
    end
    if captured then
      if captured.session~=after.session or captured.id~=after.checkpoint or captured.capture~=after.checkpoint_capture or captured.data~=final.data then
        return failure('project_retry_checkpoint_changed','the captured checkpoint describes different progression')
      end
      return captured.token
    end
    captured={token={},slot_token=token,session=after.session,id=after.checkpoint,capture=after.checkpoint_capture,data=final.data}
    return captured.token
  end

  local function verified_slot(receipt,revision)
    local row,issue=call(verify_slot,captured.slot_token,receipt.retry_sequence)
    if not row and (revision==nil or issue.code~='secondary_slot_checkpoint_unverified') then return nil,issue end
    if not is_slot_state(row) or row.session~=receipt.session or row.restored_checkpoint~=receipt.checkpoint or row.restored_capture~=captured.capture
        or row.retry_sequence~=receipt.retry_sequence or (revision~=nil and row.revision~=revision) then
      return failure('project_retry_slot_changed','the verified slot changed during Retry reconciliation')
    end
    return row
  end

  function controller.restore_checkpoint(token,expected_sequence)
    local ok,issue=available()
    if not ok then return nil,issue end
    if expected_sequence~=nil and not integer(expected_sequence,1,9007199254740991) then
      return failure('invalid_project_retry_sequence','expected a positive Retry sequence')
    end
    if not captured or not rawequal(token,captured.token) then
      return failure('invalid_project_retry_token','expected the current bundled checkpoint token')
    end
    local row,slot_issue=call(read_slot)
    if not row then return nil,slot_issue end
    if not is_slot_state(row) or row.session~=captured.session or row.restored_checkpoint~=captured.id or row.restored_capture~=captured.capture
        or not integer(row.retry_sequence,1,9007199254740991) then
      return failure('project_retry_checkpoint_unavailable','the slot adapter did not confirm Retry of the captured checkpoint')
    end
    local sequence=row.retry_sequence
    if expected_sequence~=nil and sequence~=expected_sequence then
      return failure('project_retry_sequence_changed','the adapter no longer reports the requested Retry sequence')
    end
    if sequence<completed or (pending and sequence<pending.sequence) then
      return failure('stale_project_retry','the Retry notification is older than the current reconciliation')
    end
    if sequence==completed then return true,nil,false end
    local receipt={session=row.session,checkpoint=row.restored_checkpoint,retry_sequence=sequence}
    local state,state_issue=snapshot()
    if not state then return nil,state_issue end
    if not pending or pending.sequence~=sequence then pending={sequence=sequence,before=state} end
    if state.data~=captured.data and not same_progression(state,pending.before) then
      return failure('project_retry_progression_changed','progression changed during pending Retry reconciliation')
    end

    if not pending.slot_revision then
      local restored,restore_issue=call(restore_slot,captured.slot_token,sequence)
      if not restored then return nil,restore_issue end
    end
    local verified,verify_issue=verified_slot(receipt,pending.slot_revision)
    if not verified then return nil,verify_issue end
    pending.slot_revision=verified.revision

    local current,current_issue=snapshot()
    if not current then return nil,current_issue end
    if current.data~=captured.data then
      if not same_progression(current,pending.before) then
        return failure('project_retry_progression_changed','progression changed before applying Retry')
      end
      verified,verify_issue=verified_slot(receipt,pending.slot_revision)
      if not verified then return nil,verify_issue end
      local applied,apply_issue=call(restore_progression,current.revision,captured.data,
        {session=receipt.session,checkpoint=receipt.checkpoint,retry_sequence=sequence})
      if not applied then return nil,apply_issue end
      if applied~=true then return failure('project_retry_progression_unverified','progression restore was not confirmed') end
      current,current_issue=snapshot()
      if not current then return nil,current_issue end
      if current.data~=captured.data then
        return failure('project_retry_progression_unverified','progression does not match the captured checkpoint')
      end
    end
    verified,verify_issue=verified_slot(receipt,pending.slot_revision)
    if not verified then return nil,verify_issue end
    completed,pending=sequence,nil
    return true,nil,true
  end

  function controller.close()
    if closed then return true end
    local ok,issue=available()
    if not ok then return nil,issue end
    closed,captured,pending=true,nil,nil
    return true
  end
  return controller
end

return exports
