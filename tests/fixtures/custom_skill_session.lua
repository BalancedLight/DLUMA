-- Run from repository root with Lua 5.4.
dluma={hud={},_source_fingerprint=function() return 7 end}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
local tree={id='arena:tree',label='Arena',skills={
  {id='brace',label='Brace',action='arena:brace',cost=2,max_rank=2},
  {id='guard',label='Guard',requires={'brace'},cost=1}
}}
local function fail(code,value,problem)
  assert(value==nil and problem and problem.code==code,problem and problem.code or 'unexpected success')
end
assert(type(std.new_skill_session)=='function','skill session API missing')
fail('invalid_skill_state',std.new_skill_session(tree,{guard=1},5))
local source={}
local session=assert(std.new_skill_session(tree,source,5))
local other=assert(std.new_skill_session(tree,{},5))
tree.skills[1].cost=100; source.brace=2
fail('skill_prerequisite_missing',session.unlock('guard'))
fail('skill_action_missing',session.unlock('brace'))
assert(session.snapshot().points==5 and session.snapshot().ranks.brace==nil)
assert(session.bind_action('arena:brace',function() return false end))
fail('duplicate_skill_action',session.bind_action('arena:brace',function() end))
fail('skill_action_rejected',session.unlock('brace'))
assert(session.unbind_action('arena:brace'))
assert(session.bind_action('arena:brace',function() error('test') end))
fail('skill_action_failed',session.unlock('brace'))
assert(session.snapshot().points==5)
assert(session.unbind_action('arena:brace'))
local calls=0
assert(session.bind_action('arena:brace',function(event)
  calls=calls+1
  assert(event.tree_id=='arena:tree' and event.skill_id=='brace')
  assert(event.previous_rank==calls-1 and event.rank==calls and event.cost==2)
  fail('skill_session_busy',session.unlock('brace'))
  fail('skill_session_busy',session.close())
  event.rank=99
end))
fail('skill_action_missing',other.unlock('brace'))
local result=assert(session.unlock('brace'))
assert(result.rank==1 and result.points==3 and calls==1)
result.ranks.brace=99
assert(session.snapshot().ranks.brace==1)
assert(session.unlock('guard').rank==1)
assert(session.unlock('brace').rank==2 and calls==2)
fail('skill_max_rank',session.unlock('brace'))
local snapshot=session.snapshot()
tree.skills[1].cost=2
local restored=assert(std.new_skill_session(tree,snapshot.ranks,snapshot.points))
assert(restored.snapshot().ranks.guard==1 and restored.snapshot().points==0)
assert(session.close() and session.close())
fail('skill_session_closed',session.unlock('brace'))
fail('skill_session_closed',session.bind_action('arena:brace',function() end))
assert(other.snapshot().points==5)
print('PASS custom skill sessions: dispatch, prerequisites, retries, independent ownership, snapshots and close')
