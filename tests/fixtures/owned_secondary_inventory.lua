-- Owned host integration. This is independent of the native Player inventory.
dluma = {hud={}, _source_fingerprint=function() return 7 end}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
local function failed(value, problem, code)
  assert(value==nil and type(problem)=='table' and type(problem.code)=='string')
  if code then assert(problem.code==code, problem.code) end
end
local function item_equal(a,b)
  return a and b and a.id==b.id and a.instance_id==b.instance_id
    and a.quantity==b.quantity and a.payload==b.payload
end
local function same_snapshot(a,b)
  if a.session~=b.session or a.revision~=b.revision then return false end
  for i=1,4 do
    if a.slots[i] or b.slots[i] then
      if not item_equal(a.slots[i],b.slots[i]) then return false end
    end
  end
  for id,v in pairs(a.backpack) do if not item_equal(v,b.backpack[id]) then return false end end
  for id,v in pairs(b.backpack) do if not item_equal(v,a.backpack[id]) then return false end end
  return true
end

local inv=assert(std.new_owned_secondary_inventory('session-a'))
failed(std.new_owned_secondary_inventory(''))
failed(inv.give('',1))
failed(inv.give('fixture:bad',0))
failed(inv.give('fixture:bad',1.5))
failed(inv.equip(0,'missing'))
failed(inv.move(1,5))
failed(inv.unequip(5))
failed(inv.drop(-1))
failed(inv.use(0))
failed(inv.checkpoint(''))
failed(inv.continue_from({},1))
local knife=assert(inv.give('fixture:knife',2,'condition\0modifiers\255'))
local ordinary=assert(inv.give('fixture:ordinary',3,'stock'))
local spare=assert(inv.give('fixture:spare',1))
assert(inv.equip(4,knife) and inv.equip(1,ordinary))
local before=inv.snapshot()
assert(before.slots[4].instance_id==knife and before.slots[4].payload=='condition\0modifiers\255')
before.slots[4].payload='changed'
assert(inv.snapshot().slots[4].payload=='condition\0modifiers\255')

local owner=assert(inv.new_owner())
local other=assert(inv.new_owner())
local slot=assert(owner.controller(4))
local foreign=assert(other.controller(4))
local rev=assert(slot.snapshot()).revision
assert(inv.give('fixture:later',1))
do local value,problem=slot.claim('fixture:ward',{},rev); failed(value,problem,'secondary_slot_revision_changed') end
assert(slot.claim('fixture:ward',{use_policy='unlimited'}))
local claimed=assert(slot.snapshot())
assert(claimed.item.id=='fixture:ward' and claimed.reservation.displaced_instance_id==knife)
failed(foreign.claim('fixture:other',{}))
failed(foreign.release())

local frozen=inv.snapshot()
do local value,problem=inv.move(4,2); failed(value,problem,'secondary_slot_reserved') end
assert(same_snapshot(frozen,inv.snapshot()))
do local value,problem=inv.move(1,4); failed(value,problem,'secondary_slot_reserved') end
assert(same_snapshot(frozen,inv.snapshot()))
do local value,problem=inv.equip(4,spare); failed(value,problem,'secondary_slot_reserved') end
assert(same_snapshot(frozen,inv.snapshot()))
do local value,problem=inv.unequip(4); failed(value,problem,'secondary_slot_reserved') end
assert(same_snapshot(frozen,inv.snapshot()))
do local value,problem=inv.drop(4); failed(value,problem,'secondary_slot_reserved') end
assert(same_snapshot(frozen,inv.snapshot()))

local first=assert(inv.use(4))
local second=assert(inv.use(4))
assert(first.instance_id==claimed.item.instance_id and second.instance_id==first.instance_id)
assert(first.consumed==false and second.consumed==false and first.remaining==second.remaining)
local used=assert(inv.use(1))
assert(used.instance_id==ordinary and used.consumed==true and used.remaining==2)
assert(inv.move(1,2) and inv.unequip(2) and inv.equip(1,ordinary))

local token=assert(inv.checkpoint('checkpoint-a'))
local slot_token=assert(slot.capture_checkpoint('checkpoint-a'))
assert(slot.replace('fixture:ward-two'))
local restored,problem,changed=inv.continue_from(token,1)
assert(restored and problem==nil and changed==true)
assert(slot.restore_checkpoint(slot_token,1))
assert(slot.verify_restored_checkpoint(slot_token,1).retry_sequence==1)
local restored_slot=assert(slot.snapshot())
assert(restored_slot.item.instance_id==claimed.item.instance_id and restored_slot.item.id=='fixture:ward')
assert(slot.replace('fixture:ward-two'))
local after=inv.snapshot()
restored,problem,changed=inv.continue_from(token,1)
assert(restored and problem==nil and changed==false and same_snapshot(after,inv.snapshot()))
failed(inv.checkpoint('checkpoint-a'))

assert(slot.release())
local released=inv.snapshot()
assert(released.slots[4].instance_id==knife and released.slots[4].quantity==2)
assert(released.slots[4].payload=='condition\0modifiers\255')
assert(slot.release() and same_snapshot(released,inv.snapshot()))
local next_id=assert(inv.give('fixture:later',1))
assert(next_id~=knife and next_id~=claimed.item.instance_id)
assert(owner.close() and owner.close())
assert(other.close())

local control=assert(std.new_owned_secondary_inventory('session-b'))
local gear=assert(control.give('fixture:gear',1,'custom'))
assert(control.equip(4,gear))
local controller_owner=assert(control.new_owner())
local c=assert(controller_owner.controller(4))
assert(c.claim('fixture:ward',{use_policy='stock'}))
local abandoned=assert(control.checkpoint('checkpoint-before-close'))
local receipt=assert(control.use(4))
assert(receipt.consumed and receipt.remaining==0)
assert(c.snapshot().item.quantity==0)
assert(controller_owner.close())
failed(control.continue_from(abandoned,1))
local original=control.snapshot().slots[4]
assert(original.instance_id==gear and original.payload=='custom')
assert(controller_owner.close())

-- Capacity includes escrow and backpack instances and Continue restores it.
for _,bad in ipairs({0,257,-1,1.5,'2',math.huge}) do
  failed(std.new_owned_secondary_inventory('capacity',bad))
end
do
  local host=assert(std.new_owned_secondary_inventory('capacity',3))
  local original=assert(host.give('fixture:knife',1,'preserve'))
  local spare=assert(host.give('fixture:spare',1))
  assert(host.equip(4,original))
  local holder=assert(host.new_owner())
  local held=assert(holder.controller(4))
  assert(held.claim('fixture:ward',{use_policy='unlimited'}))
  local captured=assert(host.checkpoint('capacity-checkpoint'))
  local frozen=host.snapshot()
  do local v,e=host.give('fixture:overflow',1); failed(v,e,'inventory_full') end
  assert(same_snapshot(frozen,host.snapshot()))
  local other=assert(host.new_owner())
  local other_slot=assert(other.controller(2))
  do local v,e=other_slot.claim('fixture:overflow'); failed(v,e,'inventory_full') end
  assert(same_snapshot(frozen,host.snapshot()))
  assert(held.replace('fixture:ward-two'))
  assert(held.release())
  assert(host.give('fixture:new',1))
  local ok,issue,changed=host.continue_from(captured,1)
  assert(ok and issue==nil and changed)
  do local v,e=host.give('fixture:overflow',1); failed(v,e,'inventory_full') end
  assert(held.release())
  assert(host.give('fixture:after-release',1))
  assert(holder.close() and other.close())
end

-- Checkpoint identity is opaque even with adversarial equality metamethods.
do
  local host=assert(std.new_owned_secondary_inventory('opaque',4))
  local saved=assert(host.checkpoint('opaque-checkpoint'))
  local spoof=setmetatable({}, {__eq=function() return true end})
  failed(host.continue_from(spoof,1))
  local ok,issue,changed=host.continue_from(saved,1)
  assert(ok and issue==nil and changed)
end

-- Re-entering a named checkpoint creates a new capture even with identical gear.
do
  local host=assert(std.new_owned_secondary_inventory('repeat-name'))
  local owner=host.new_owner()
  local slot=assert(owner.controller(4))
  local data='old'
  local retry=assert(std.new_project_retry_controller(slot,{
    snapshot=function() return {revision=1,data=data} end,
    restore=function() error('a stale capture must never restore progression') end,
  }))
  local first=assert(host.checkpoint('entry'))
  local first_slot=assert(slot.capture_checkpoint('entry'))
  local first_retry=assert(retry.capture_checkpoint('entry'))
  assert(host.checkpoint('other'))
  data='new'
  local second=assert(host.checkpoint('entry'))
  failed(host.continue_from(first,1))
  assert(host.continue_from(second,1))
  failed(slot.restore_checkpoint(first_slot,1))
  failed(retry.restore_checkpoint(first_retry,1))
  local current=assert(retry.capture_checkpoint('entry'))
  assert(current~=first_retry and retry.restore_checkpoint(current,1))
  assert(data=='new' and owner.close())
end

-- The unlimited policy applies to one exact instance, not its item type.
do
  local host=assert(std.new_owned_secondary_inventory('instances',8))
  local normal=assert(host.give('fixture:ward',2))
  assert(host.equip(1,normal))
  local owner=assert(host.new_owner())
  local slot=assert(owner.controller(4))
  assert(slot.claim('fixture:ward',{use_policy='unlimited'}))
  local special=assert(slot.snapshot()).item.instance_id
  local a,b=assert(host.use(1)),assert(host.use(4))
  assert(a.instance_id==normal and a.consumed and a.remaining==1)
  assert(b.instance_id==special and not b.consumed and b.remaining==1)
  assert(owner.close())
end

-- Occupied ordinary replacements and independent owners retain exact items.
do
  local host=assert(std.new_owned_secondary_inventory('two-owners',8))
  local a=assert(host.give('fixture:a',1,'a'))
  local b=assert(host.give('fixture:b',1,'b'))
  local c=assert(host.give('fixture:c',1,'c'))
  assert(host.equip(1,a) and host.equip(2,b))
  assert(host.equip(1,c))
  local swapped=host.snapshot()
  assert(swapped.slots[1].instance_id==c and swapped.backpack[a].payload=='a')
  local first,second=assert(host.new_owner()),assert(host.new_owner())
  local one,two=assert(first.controller(1)),assert(second.controller(2))
  assert(one.claim('fixture:one') and two.claim('fixture:two'))
  local frozen=host.snapshot()
  assert(one.claim('fixture:one') and two.claim('fixture:two'))
  assert(same_snapshot(frozen,host.snapshot()))
  assert(one.release() and two.release())
  local released=host.snapshot()
  assert(released.slots[1].instance_id==c and released.slots[1].payload=='c')
  assert(released.slots[2].instance_id==b and released.slots[2].payload=='b')
  assert(one.release() and two.release() and same_snapshot(released,host.snapshot()))
  assert(first.close() and second.close())
end
print('PASS owned secondary inventory')
