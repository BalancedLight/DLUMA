
-- Run from repository root with Lua 5.4.
dluma={hud={},_source_fingerprint=function() return 7 end}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
local function make()
 return {id='arena:survivor',label='Survivor',skills={
   {id='sprint',label='Sprint',cost=2,max_rank=2,action='arena:apply_sprint'},
   {id='brace',label='Brace',requires={'sprint'},cost=0,icon='brace_icon'},
 }}
end
local function fail(code,v,e) assert(v==nil and e.code==code,e and e.code or 'unexpected success') end
local spec=make()
local graph=assert(std.compile_skill_tree(spec))
assert(graph.skills[1].id=='sprint' and graph.skills[2].max_rank==1)
graph.skills[2].requires[1]='changed'
assert(spec.skills[2].requires[1]=='sprint')
local ranks={sprint=1}
local plan=assert(std.plan_skill_unlock(spec,ranks,5,'sprint'))
assert(plan.rank==2 and plan.cost==2 and plan.points==3 and plan.action=='arena:apply_sprint')
assert(ranks.sprint==1 and plan.ranks~=ranks)
local free=assert(std.plan_skill_unlock(spec,ranks,0,'brace'))
assert(free.points==0 and free.rank==1 and free.action==nil)
fail('skill_max_rank',std.plan_skill_unlock(spec,plan.ranks,4,'sprint'))
fail('skill_prerequisite_missing',std.plan_skill_unlock(spec,{},5,'brace'))
fail('skill_points_insufficient',std.plan_skill_unlock(spec,{},1,'sprint'))
fail('invalid_skill_state',std.plan_skill_unlock(spec,{brace=1},9,'sprint'))
fail('invalid_skill_state',std.plan_skill_unlock(spec,{sprint=2.9},9,'sprint'))
fail('invalid_skill_state',std.plan_skill_unlock(spec,{sprint=3},9,'sprint'))
fail('unknown_skill',std.plan_skill_unlock(spec,{},9,'absent'))
spec.skills[1].requires={'brace'}
fail('skill_dependency_cycle',std.compile_skill_tree(spec))
spec=make(); spec.skills[2].requires={'missing'}
fail('unknown_skill_requirement',std.compile_skill_tree(spec))
spec=make(); spec.skills[2].id='sprint'
fail('duplicate_skill',std.compile_skill_tree(spec))
spec=make(); spec.skills[2].requires={'sprint','sprint'}
fail('invalid_skill_requirement',std.compile_skill_tree(spec))
spec=make(); spec.skills[2]=nil; spec.skills[3]={id='other',label='Other'}
fail('invalid_skill_tree',std.compile_skill_tree(spec))
spec=make(); spec.skills[1].action='action_without_namespace'
fail('invalid_skill',std.compile_skill_tree(spec))
spec=make(); spec.skills=setmetatable(spec.skills,{__index=function() error('ran metamethod') end})
fail('invalid_skill_tree',std.compile_skill_tree(spec))
print('PASS custom skills: copied tree and unlock plan, rank/points, prerequisites, cycles, invalid inputs')
