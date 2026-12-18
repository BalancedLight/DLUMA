-- Offline integration of the real Magic story and retry policy with a fake CAS inventory.
dluma={hud={},_source_fingerprint=function() return 7 end}
local api=assert(loadfile('src/dlw_lua54_stdlib.lua'))()
local std,xui=api.std,api.xui
local open_story=assert(loadfile('examples/api-lab/magic_story.lua'))()
local open_equipment=assert(loadfile('examples/magic-story-trial/magic_equipment.lua'))()
local tiers=assert(loadfile('examples/magic-story-trial/equipment_tiers.lua'))()
local function copy(value)
  if type(value)~='table' then return value end
  local out={}
  for k,v in pairs(value) do out[k]=copy(v) end
  return out
end
local function failed(value,problem)
  assert(value==nil and type(problem)=='table' and type(problem.code)=='string')
end

local records,fail_write={},false
local host={new_skill_registry=std.new_skill_registry}
function host.progress_load(slot) return copy(records[slot]) end
function host.progress_save(slot,row)
  if fail_write then return nil,{code='write_failed'} end
  records[slot]=copy(row); return true
end

-- An authored reveal is derived from the persisted story. A confirmed Retry
-- to a pre-reveal checkpoint hides the same registered rank again.
do
  local reveal_calls=0
  local before=assert(open_story(host,'pre-reveal-story',{
    on_reveal=function() reveal_calls=reveal_calls+1; return true end,
    on_ward_gate=function() error('unexpected Ward gate') end,
  }))
  local row={session='reveal-session',revision=1,checkpoint='before-reveal',
    item={id='stock',instance_id='original',quantity=3}}
  local backend={
    read_secondary_slot=function(index) assert(index==4); return copy(row) end,
    apply_secondary_slot=function() error('unchanged equipment must not be written') end,
  }
  local slot=assert(std.new_secondary_slot_controller(backend,4))
  local retry=assert(std.new_project_retry_controller(slot,assert(before.retry_provider())))
  local token=assert(retry.capture_checkpoint())
  local ranks=std.new_project_rank_registry()
  local rank=assert(ranks.register({id='fixture:magic',label='Magic',
    visible_when=before.is_revealed},assert(before.rank_provider())))
  local segment_writes,segments=0,{}
  local bar=assert(rank.bind_xp_visibility({'one','two','three','four'},function(path,visible)
    segment_writes=segment_writes+1; segments[path]=visible; return true
  end))
  local hidden,hidden_problem=bar.refresh()
  assert(hidden==nil and hidden_problem.code=='project_rank_hidden' and segment_writes==0)
  local menu=assert(xui.new_project_rank_menu(ranks))
  assert(#assert(menu.cards())==0)
  failed(menu.select_rank('fixture:magic'))
  assert(before.signal() and reveal_calls==1 and before.snapshot().reveal==2)
  assert(bar.refresh()==4 and segment_writes==4 and segments.one and not segments.two
    and not segments.three and not segments.four)
  assert(bar.refresh()==0 and segment_writes==4)
  assert(#assert(menu.cards())==1 and menu.select_rank('fixture:magic'))
  local _,ticket=menu.preview_purchase('ward'); assert(ticket)
  row.restored_checkpoint='before-reveal'; row.retry_sequence=1
  assert(retry.restore_checkpoint(token))
  assert(before.snapshot().reveal==0 and reveal_calls==1 and #assert(menu.cards())==0)
  hidden,hidden_problem=bar.refresh()
  assert(hidden==nil and hidden_problem.code=='project_rank_hidden' and segment_writes==4)
  assert(records['pre-reveal-story'].data:sub(1,8)=='MST1\n00\n')
  local purchase,problem=menu.confirm(ticket)
  assert(purchase==nil and problem.code=='invalid_project_rank_menu_ticket')
  failed(menu.select_rank('fixture:magic'))
  menu.close(); ranks.close(); retry.close(); slot.close(); before.close()
end

local reveals,gates=0,0
-- Previously saved Ward I remains loadable on the two-level XP curve.
records['legacy-ward']={version=1,checkpoint='magic-story-v1',
  data='MST1\n22\nDLS1\nlab:magic-story\n2:25:0:2\nspark=1\nward=1\n'}
local legacy=assert(open_story(host,'legacy-ward',{
  on_reveal=function() error('saved reveal must not replay') end,
  on_ward_gate=function() error('saved Ward grant must not replay') end,
}))
assert(legacy.resume() and legacy.snapshot().skill.skills.ranks.ward==1)
assert(legacy.close())

local story=assert(open_story(host,'fixture-story',{
  on_reveal=function() reveals=reveals+1; return true end,
  on_ward_gate=function() gates=gates+1; return true end,
}))
assert(story.signal() and reveals==1)
local snapshot=story.snapshot()
assert(snapshot.reveal==2 and snapshot.ward_gate==0
  and snapshot.skill.progression.level==2 and snapshot.skill.progression.xp==25
  and snapshot.skill.skills.points==1 and snapshot.skill.skills.ranks.ward==nil)

local checkpoint_id='MagicRespawnCheckpoint'
local inventory={row={session='session-a',revision=1,checkpoint=checkpoint_id,
  item={id='stock',instance_id='original',quantity=3}},writes=0}
inventory.saved=copy(inventory.row)
local adapter={}
function adapter.read_secondary_slot(index)
  assert(index==4)
  return copy(inventory.row)
end
function adapter.apply_secondary_slot(index,session,revision,request)
  assert(index==4 and session==inventory.row.session and revision==inventory.row.revision)
  if request.kind=='claim' then
    inventory.row.item={id=request.item_id,instance_id='wand-instance',quantity=1}
    inventory.row.reservation={id='wand-reservation',owned=true,displaced_instance_id='original',
      use_policy=request.use_policy,count_display=request.count_display}
  elseif request.kind=='replace' then
    assert(request.instance_id==inventory.row.item.instance_id and request.reservation_id==inventory.row.reservation.id)
    inventory.row.item.id=request.item_id
  elseif request.kind=='restore' then
    assert(request.checkpoint==checkpoint_id and request.retry_sequence==inventory.row.retry_sequence)
    local sequence=inventory.row.retry_sequence
    inventory.row=copy(inventory.saved)
    inventory.row.restored_checkpoint=checkpoint_id; inventory.row.retry_sequence=sequence
  else error('unexpected inventory request') end
  inventory.row.revision=revision+1; inventory.writes=inventory.writes+1
  return true
end
local slot=assert(std.new_secondary_slot_controller(adapter,4))
local equipment=assert(open_equipment(slot,tiers))
assert(equipment.reconcile(snapshot) and inventory.writes==0)
local retry=assert(std.new_project_retry_controller(slot,assert(story.retry_provider())))
local token=assert(retry.capture_checkpoint(checkpoint_id))
local rank_registry=std.new_project_rank_registry()
assert(rank_registry.register({id='fixture:magic',label='Magic',
  visible_when=story.is_revealed},assert(story.rank_provider())))
local menu=assert(xui.new_project_rank_menu(rank_registry))
local old_view=assert(xui.new_project_rank_menu(rank_registry))
assert(old_view.select_rank('fixture:magic'))
local old_plan,old_ticket=old_view.preview_purchase('ward')
assert(old_plan and old_ticket)
assert(menu.select_rank('fixture:magic'))
local plan,ticket=menu.preview_purchase('ward')
assert(plan and ticket and menu.confirm(ticket))
assert(equipment.reconcile(story.snapshot()))
assert(story.snapshot().skill.skills.ranks.ward==1 and gates==1 and inventory.writes==1
  and inventory.row.item.id==tiers.tiers[1] and inventory.row.reservation.use_policy=='unlimited')
assert(story.complete_ward_training() and story.snapshot().skill.skills.points==1)
assert(menu.select_rank('fixture:magic'))
plan,ticket=menu.preview_purchase('ward')
assert(plan and ticket and menu.confirm(ticket))
assert(equipment.reconcile(story.snapshot()) and inventory.row.item.id==tiers.tiers[2]
  and inventory.row.reservation.displaced_instance_id=='original')
assert(story.snapshot().skill.skills.ranks.ward==2 and gates==1 and inventory.writes==2)

-- An absent or unrelated host Retry receipt cannot undo the purchase.
failed(retry.restore_checkpoint(token))
inventory.row.restored_checkpoint='different'; inventory.row.retry_sequence=1
failed(retry.restore_checkpoint(token))
assert(story.snapshot().skill.skills.ranks.ward==2 and inventory.writes==2 and gates==1)

inventory.row.restored_checkpoint=checkpoint_id
fail_write=true
failed(retry.restore_checkpoint(token,1))
assert(inventory.writes==3 and story.snapshot().skill.skills.ranks.ward==2 and gates==1)
fail_write=false
assert(retry.restore_checkpoint(token,1))
snapshot=story.snapshot()
assert(inventory.writes==3 and inventory.row.reservation==nil
  and inventory.row.item.id=='stock' and inventory.row.item.instance_id=='original'
  and inventory.row.item.quantity==3)
assert(snapshot.reveal==2 and snapshot.ward_gate==0 and snapshot.skill.progression.level==2
  and snapshot.skill.progression.xp==25 and snapshot.skill.skills.points==1
  and snapshot.skill.skills.ranks.ward==nil and reveals==1 and gates==1)
assert(equipment.reconcile(snapshot) and inventory.writes==3)
local stale,stale_problem=old_view.confirm(old_ticket)
assert(stale==nil and stale_problem.code=='project_rank_purchase_changed')
assert(story.snapshot().skill.skills.points==1 and gates==1)
old_view.close()

-- A later legitimate purchase survives replay of the consumed receipt.
assert(menu.select_rank('fixture:magic'))
plan,ticket=menu.preview_purchase('ward'); assert(plan and ticket and menu.confirm(ticket))
assert(story.snapshot().skill.skills.ranks.ward==1 and gates==2)
assert(retry.restore_checkpoint(token))
assert(story.snapshot().skill.skills.ranks.ward==1 and inventory.writes==3 and gates==2)

menu.close(); rank_registry.close(); retry.close(); slot.close(); story.close()

-- The same Lab story and equipment logic can use the owned inventory host.
-- Its Continue is an owned-host receipt, independent of the Player backend.
do
  local ward_grants=0
  local lab_story=assert(open_story(host,'owned-retry-story',{
    on_reveal=function() return true end,
    on_ward_gate=function() ward_grants=ward_grants+1; return true end,
  }))
  local owned=assert(std.new_owned_secondary_inventory('owned-lab-session'))
  local knife=assert(owned.give('fixture:knife',3,'condition\0modifier'))
  assert(owned.equip(4,knife))
  local owner=assert(owned.new_owner())
  local lab_slot=assert(owner.controller(4))
  local lab_equipment=assert(open_equipment(lab_slot,tiers))
  local lab_retry=assert(std.new_project_retry_controller(lab_slot,assert(lab_story.retry_provider())))

  assert(lab_story.signal() and lab_story.unlock_ward() and ward_grants==1)
  assert(lab_equipment.reconcile(lab_story.snapshot()))
  local first=assert(lab_slot.snapshot())
  assert(first.item.id==tiers.tiers[1] and first.reservation.displaced_instance_id==knife)
  local cast_a,cast_b=assert(owned.use(4)),assert(owned.use(4))
  assert(cast_a.instance_id==first.item.instance_id and cast_b.instance_id==first.item.instance_id)
  assert(not cast_a.consumed and not cast_b.consumed and cast_a.remaining==cast_b.remaining)

  local inventory_token=assert(owned.checkpoint('owned-checkpoint'))
  local retry_token=assert(lab_retry.capture_checkpoint('owned-checkpoint'))
  assert(lab_story.complete_ward_training())
  local provider=assert(lab_story.rank_provider())
  assert(provider.unlock('ward'))
  assert(lab_equipment.reconcile(lab_story.snapshot()))
  assert(lab_slot.snapshot().item.id==tiers.tiers[2] and ward_grants==1)
  local ok,problem,changed=owned.continue_from(inventory_token,1)
  assert(ok and not problem and changed)
  ok,problem,changed=lab_retry.restore_checkpoint(retry_token,1)
  assert(ok and not problem and changed)
  assert(lab_story.snapshot().skill.skills.ranks.ward==1)
  assert(lab_slot.snapshot().item.instance_id==first.item.instance_id and ward_grants==1)
  ok,problem,changed=owned.continue_from(inventory_token,1)
  assert(ok and not problem and changed==false)
  ok,problem,changed=lab_retry.restore_checkpoint(retry_token,1)
  assert(ok and not problem and changed==false and ward_grants==1)

  assert(lab_equipment.release())
  local restored=owned.snapshot()
  assert(restored.slots[4].instance_id==knife and restored.slots[4].quantity==3
    and restored.slots[4].payload=='condition\0modifier')
  local revision=restored.revision
  assert(lab_equipment.release() and owned.snapshot().revision==revision)
  assert(owner.close() and owner.close() and owned.snapshot().revision==revision)
  lab_retry.close(); lab_slot.close(); lab_story.close()
end
print('PASS magic story retry')
