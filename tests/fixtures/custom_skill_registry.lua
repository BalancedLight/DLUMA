dluma={hud={},_source_fingerprint=function() return 7 end,_test_warnings={}}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
local warnings=dluma._test_warnings
if warnings then
  dluma.log=function(level,message)
    assert(level=='warn')
    warnings[#warnings+1]=message
  end
end
local tree={id='fixture:magic',label='Magic',skills={
  {id='spark',label='Spark',icon='spark',max_rank=1},
  {id='guard',label='Guard',requires={'spark'},cost=1}
}}
local function fail(code,value,problem)
  assert(value==nil and problem and problem.code==code,problem and problem.code or 'unexpected success')
end
local registry=std.new_skill_registry()
local curve={100,150}
local handle=assert(registry.register(tree,curve,{ranks={spark=1}}))
assert(registry.get('fixture:magic')==handle)
fail('duplicate_skill_tree',registry.register(tree,curve))
local events={}
local token=assert(handle.on_change(function(event)
  local granted,grant_error=handle.grant_xp(1)
  local closed,close_error=registry.close()
  local saved=handle.save()
  events[#events+1]={kind=event.kind,granted=granted,grant_error=grant_error,
    closed=closed,close_error=close_error,saved=saved}
  event.snapshot.skills.ranks.spark=99
end))
local calls=0
assert(handle.set_use_handler('spark',function(event)
  calls=calls+1
  assert(event.rank==1)
  fail('skill_registry_busy',handle.close())
  fail('skill_registry_busy',registry.register(tree,curve))
  return 125
end))
tree.skills[1].label='changed'; curve[1]=999
local used=assert(handle.use_skill('spark'))
assert(used.xp_awarded==125 and calls==1)
local state=assert(handle.snapshot())
assert(state.progression.level==2 and state.progression.xp==25 and state.skills.points==1)
assert(state.skills.ranks.spark==1 and handle.describe_tree().skills[1].label=='Spark')
assert(#events==1 and events[1].kind=='use')
fail('skill_registry_busy',events[1].granted,events[1].grant_error)
fail('skill_registry_busy',events[1].closed,events[1].close_error)
assert(events[1].saved==handle.save())
assert(handle.preview_unlock('guard').rank==1 and handle.unlock('guard').rank==1)
assert(handle.snapshot().skills.points==0 and handle.snapshot().skills.ranks.guard==1)
assert(#events==2 and events[2].kind=='unlock')
fail('skill_registry_busy',events[2].granted,events[2].grant_error)
fail('skill_registry_busy',events[2].closed,events[2].close_error)
assert(events[2].saved==handle.save() and events[2].saved~=events[1].saved)
assert(handle.off_change(token) and not handle.off_change(token))
local writes=0
local bar=assert(handle.bind_xp_visibility({'one','two'},function()
  fail('skill_registry_busy',handle.close())
  writes=writes+1; return true
end))
assert(bar.refresh()==2 and writes==2 and bar.refresh()==0)
local blob=assert(handle.save())
assert(handle.close() and handle.close() and registry.get('fixture:magic')==nil)
fail('skill_registry_handle_closed',bar.refresh())
tree.skills[1].label='Spark'; curve[1]=100
local restored=assert(registry.register(tree,curve,{saved=blob}))
assert(restored.snapshot().progression.level==2 and restored.snapshot().progression.xp==25)
assert(restored.snapshot().skills.ranks.guard==1 and restored.snapshot().skills.points==0)
fail('invalid_skill_registry_options',registry.register({id='fixture:other',label='x',skills={{id='x',label='x'}}},{1},{saved=blob,points=0}))
assert(restored.set_use_handler('spark',function() return false end))
fail('skill_use_rejected',restored.use_skill('spark'))
assert(restored.set_use_handler('spark',function() return -1 end))
fail('invalid_skill_use_xp',restored.use_skill('spark'))
assert(restored.snapshot().progression.xp==25)
local policy_events={}
assert(restored.on_change(function(event)
  policy_events[#policy_events+1]=event
end))
assert(restored.set_enabled('spark',false))
fail('skill_disabled',restored.use_skill('spark'))
assert(restored.set_enabled('spark',false))
assert(restored.set_enabled('spark',true) and restored.snapshot().skills.ranks.spark==1)
assert(#policy_events==2)
assert(policy_events[1].kind=='enabled' and policy_events[1].skill_id=='spark')
assert(policy_events[1].enabled==false and policy_events[1].snapshot.skills.ranks.spark==1)
assert(policy_events[2].kind=='enabled' and policy_events[2].skill_id=='spark')
assert(policy_events[2].enabled==true and policy_events[2].snapshot.skills.ranks.spark==1)
assert(registry.close() and registry.close())
fail('skill_registry_handle_closed',restored.snapshot())
local full=std.new_skill_registry()
local limit=assert(full.register(tree,{1},{ranks={spark=1},points=1000000000}))
assert(limit.set_use_handler('spark',function() return 1 end))
fail('skill_points_overflow',limit.use_skill('spark'))
assert(limit.snapshot().progression.level==1 and limit.snapshot().progression.xp==0)

local function within_coroutine(action)
  local thread=coroutine.create(action)
  local ok,result=coroutine.resume(thread)
  local finished=coroutine.status(thread)=='dead'
  coroutine.close(thread)
  assert(ok,result)
  assert(finished,'skill operation yielded to its caller')
end
local guarded=std.new_skill_registry()
local guarded_tree=assert(guarded.register(tree,curve,{ranks={spark=1},points=1}))
local function yield_callback()
  coroutine.yield()
  error('yielding skill callback was resumed')
end
assert(guarded_tree.set_use_handler('spark',yield_callback))
within_coroutine(function() fail('skill_use_failed',guarded_tree.use_skill('spark')) end)
assert(guarded_tree.snapshot().progression.xp==0)
assert(guarded_tree.set_unlock_handler('guard',yield_callback))
within_coroutine(function() fail('skill_action_failed',guarded_tree.unlock('guard')) end)
assert(guarded_tree.snapshot().skills.points==1 and not guarded_tree.snapshot().skills.ranks.guard)
local listener_mode='yield'
local listener_token=assert(guarded_tree.on_change(function()
  if listener_mode=='yield' then yield_callback() end
  if listener_mode=='error' then error('private fixture reason') end
end))
local notifications=0
assert(guarded_tree.on_change(function() notifications=notifications+1 end))
within_coroutine(function() assert(guarded_tree.grant_xp(1)) end)
assert(notifications==1 and guarded_tree.snapshot().progression.xp==1)
within_coroutine(function() assert(guarded_tree.grant_xp(1)) end)
if warnings then assert(#warnings==1) end
listener_mode='ok'
assert(guarded_tree.grant_xp(1))
listener_mode='error'
assert(guarded_tree.grant_xp(1))
assert(notifications==4 and guarded_tree.snapshot().progression.xp==4)
if warnings then
  local message=('skill_change_listener_failed tree=fixture:magic event=xp token=%d'):format(listener_token)
  assert(#warnings==2 and warnings[1]==message and warnings[2]==message)
end
assert(guarded_tree.off_change(listener_token))
local should_yield=true
local guarded_bar=assert(guarded_tree.bind_xp_visibility({'one'},function()
  if should_yield then yield_callback() end
  return true
end))
within_coroutine(function() fail('skill_xp_bar_update_failed',guarded_bar.refresh()) end)
should_yield=false
assert(guarded_bar.refresh()==1)
assert(guarded_tree.set_unlock_handler('guard',nil) and guarded_tree.unlock('guard'))
assert(guarded_tree.snapshot().skills.ranks.guard==1 and guarded_tree.snapshot().skills.points==0)
assert(guarded.close())
local watcher=assert(std.new_skill_rank_watcher('guard',2,yield_callback))
assert(watcher.sample(1,0).kind=='baseline')
within_coroutine(function() fail('skill_observer_failed',watcher.sample(1,1)) end)
assert(watcher.sample(1,1).kind=='unchanged' and watcher.close())
print('PASS custom skill registry')
