-- Authoritative equipment for a project-owned inventory in one map session.
local context = ...
local exports = {}

local function failure(code, message)
  return context.error_of(code, message, 'std.owned_secondary_inventory')
end

local function identity(value)
  return type(value) == 'string' and #value > 0 and #value <= 128 and not value:find('%c')
end

local function copy_table(source)
  local copy = {}
  for key, value in pairs(source) do copy[key] = value end
  return copy
end

function exports.new_owned_secondary_inventory(session, capacity)
  if not identity(session) then return failure('invalid_inventory_session', 'expected a session identifier') end
  if capacity == nil then capacity = 256 end
  if not context.bounded_integer(capacity, 1, 256) then
    return failure('invalid_inventory_capacity', 'expected a capacity from 1 through 256 instances')
  end
  local inventory = {}
  local slots, backpack, reservations = {}, {}, {}
  local revision, max_revision = 0, 9007199254740991
  local instances = 0
  local checkpoint, restored_token, last_sequence = nil, nil, 0
  local capture_number = 0

  -- Records are immutable after insertion. Checkpoints and escrow retain
  -- the original records; public snapshots never return these tables.
  local function item(id, quantity, payload)
    return {id=id, instance_id='item-' .. revision, quantity=quantity, payload=payload}
  end

  local function advance()
    if revision >= max_revision then return failure('inventory_revision_limit', 'session revision limit reached') end
    revision = revision + 1
    return true
  end

  local function editable(slot)
    if not context.bounded_integer(slot, 1, 4) then
      return failure('invalid_secondary_slot', 'expected a secondary slot from 1 through 4')
    end
    if reservations[slot] then return failure('secondary_slot_reserved', 'the secondary slot is reserved') end
    return true
  end

  local function empty()
    return failure('secondary_slot_empty', 'the secondary slot has no usable item')
  end

  local function full()
    return failure('inventory_full', 'inventory instance capacity reached')
  end

  function inventory.snapshot()
    local result = {session=session, revision=revision, slots={}, backpack={}}
    for slot, record in pairs(slots) do result.slots[slot] = copy_table(record) end
    for instance, record in pairs(backpack) do result.backpack[instance] = copy_table(record) end
    return result
  end

  function inventory.give(id, quantity, payload)
    if payload == nil then payload = '' end
    if not identity(id) or not context.bounded_integer(quantity, 1, 2147483647) or type(payload) ~= 'string' then
      return failure('invalid_inventory_item', 'expected an item identifier, positive quantity and optional byte string')
    end
    if instances >= capacity then return full() end
    local ok, issue = advance()
    if not ok then return nil, issue end
    local record = item(id, quantity, payload)
    backpack[record.instance_id] = record
    instances = instances + 1
    return record.instance_id
  end

  function inventory.equip(slot, instance)
    local ok, issue = editable(slot)
    if not ok then return nil, issue end
    local incoming = identity(instance) and backpack[instance]
    if not incoming then return failure('inventory_item_unavailable', 'the instance is absent from the backpack') end
    local outgoing = slots[slot]
    ok, issue = advance()
    if not ok then return nil, issue end
    if outgoing then backpack[outgoing.instance_id] = outgoing end
    slots[slot], backpack[instance] = incoming, nil
    return true
  end

  function inventory.move(source, destination)
    local ok, issue = editable(source)
    if not ok then return nil, issue end
    ok, issue = editable(destination)
    if not ok then return nil, issue end
    if not slots[source] then return empty() end
    if source == destination then return true end
    ok, issue = advance()
    if not ok then return nil, issue end
    slots[source], slots[destination] = slots[destination], slots[source]
    return true
  end

  local function remove(slot, keep)
    local ok, issue = editable(slot)
    if not ok then return nil, issue end
    local record = slots[slot]
    if not record then return empty() end
    ok, issue = advance()
    if not ok then return nil, issue end
    if keep then backpack[record.instance_id] = record
    else instances = instances - 1 end
    slots[slot] = nil
    return copy_table(record)
  end
  function inventory.unequip(slot) return remove(slot, true) end
  function inventory.drop(slot) return remove(slot, false) end

  function inventory.use(slot)
    if not context.bounded_integer(slot, 1, 4) then
      return failure('invalid_secondary_slot', 'expected a secondary slot from 1 through 4')
    end
    local record, reservation = slots[slot], reservations[slot]
    if not record or record.quantity == 0 then return empty() end
    local consumed = not reservation or reservation.use_policy == 'stock'
    local remaining = record.quantity
    if consumed then
      local ok, issue = advance()
      if not ok then return nil, issue end
      remaining = remaining - 1
      if remaining > 0 or reservation then
        local updated = copy_table(record)
        updated.quantity = remaining
        slots[slot] = updated
      else
        slots[slot] = nil
        instances = instances - 1
      end
    end
    return {id=record.id, instance_id=record.instance_id, consumed=consumed, remaining=remaining}
  end

  function inventory.checkpoint(id)
    if not identity(id) then return failure('invalid_inventory_checkpoint', 'expected a checkpoint identifier') end
    if checkpoint and checkpoint.id == id then
      if checkpoint.revision ~= revision then
        return failure('inventory_checkpoint_changed', 'this checkpoint already identifies a different inventory state')
      end
      return checkpoint.token
    end
    if capture_number == max_revision then return failure('inventory_checkpoint_limit', 'session checkpoint limit reached') end
    capture_number = capture_number + 1
    checkpoint = {id=id, capture=capture_number, token={}, revision=revision, instances=instances, slots=copy_table(slots),
      backpack=copy_table(backpack), reservations=copy_table(reservations)}
    return checkpoint.token
  end

  function inventory.continue_from(token, sequence)
    if not checkpoint or not rawequal(token, checkpoint.token) or not context.bounded_integer(sequence, 1, max_revision) then
      return failure('invalid_inventory_retry', 'expected the current checkpoint token and a positive Retry sequence')
    end
    if sequence == last_sequence and rawequal(token, restored_token) then return true, nil, false end
    if sequence <= last_sequence then return failure('stale_inventory_retry', 'Retry sequence has already passed') end
    local saved_slots, saved_bag, saved_reservations =
      copy_table(checkpoint.slots), copy_table(checkpoint.backpack), copy_table(checkpoint.reservations)
    local ok, issue = advance()
    if not ok then return nil, issue end
    slots, backpack, reservations = saved_slots, saved_bag, saved_reservations
    instances = checkpoint.instances
    checkpoint.revision, restored_token, last_sequence = revision, token, sequence
    return true, nil, true
  end

  local function release(slot)
    slots[slot] = reservations[slot].displaced
    reservations[slot] = nil
    instances = instances - 1
  end

  function inventory.new_owner()
    local owner, adapter, closed = {}, {}, false
    local owner_key = {}
    local function expired()
      return failure('secondary_slot_owner_closed', 'the reservation owner has retired')
    end

    function adapter.read_secondary_slot(slot)
      if closed then return expired() end
      local record, held = slots[slot], reservations[slot]
      local row = {session=session, revision=revision, item=record and copy_table(record)}
      if held then
        row.reservation = {id=held.id, owned=held.owner==owner_key, use_policy=held.use_policy,
          count_display=held.count_display, displaced_instance_id=held.displaced and held.displaced.instance_id}
      end
      if checkpoint then
        if checkpoint.revision == revision then row.checkpoint, row.checkpoint_capture = checkpoint.id, checkpoint.capture end
        if rawequal(checkpoint.token, restored_token) then
          row.restored_checkpoint, row.retry_sequence = checkpoint.id, last_sequence
          row.restored_capture = checkpoint.capture
        end
      end
      return row
    end

    function adapter.apply_secondary_slot(slot, expected_session, expected_revision, request)
      if closed then return expired() end
      if session ~= expected_session or revision ~= expected_revision then
        return failure('secondary_slot_revision_changed', 'inventory changed before commit')
      end
      local held, current = reservations[slot], slots[slot]
      if request.kind == 'restore' then
        -- Continue restores the entire inventory and its escrow together.
        -- A later slot-only overwrite would discard a subsequent action.
        return failure('secondary_slot_checkpoint_unverified', 'slot has changed since Continue')
      end
      if request.kind == 'claim' then
        if held then return failure('secondary_slot_conflict', 'the slot already has a reservation') end
        if instances >= capacity then return full() end
      elseif request.kind ~= 'release' and request.kind ~= 'replace' then
        return failure('invalid_slot_operation', 'unrecognized reservation operation')
      elseif not held or held.owner ~= owner_key or held.id ~= request.reservation_id or
          current.instance_id ~= request.instance_id then
        return failure('secondary_slot_conflict', 'reservation or equipped instance changed')
      end
      local ok, issue = advance()
      if not ok then return nil, issue end
      if request.kind == 'claim' then
        reservations[slot] = {id='reservation-' .. revision, owner=owner_key, displaced=current,
          use_policy=request.use_policy, count_display=request.count_display}
        instances = instances + 1
      end
      if request.kind == 'release' then release(slot)
      else slots[slot] = item(request.item_id, 1, '') end
      return true
    end

    function owner.controller(slot)
      if closed then return expired() end
      return context.new_secondary_slot_controller(adapter, slot)
    end

    function owner.close()
      if closed then return true end
      -- Check that a revision is available before releasing any slot or checkpoint.
      for slot = 1, 4 do
        local held = reservations[slot]
        if held and held.owner == owner_key then
          local ok, issue = advance()
          if not ok then return nil, issue end
          break
        end
      end
      for slot = 1, 4 do
        local held = reservations[slot]
        if held and held.owner == owner_key then release(slot) end
        local saved = checkpoint and checkpoint.reservations[slot]
        if saved and saved.owner == owner_key then checkpoint = nil end
      end
      closed = true
      return true
    end
    return owner
  end
  return inventory
end

return exports
