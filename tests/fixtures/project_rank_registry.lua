dluma={hud={},_source_fingerprint=function() return 7 end}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std

local function fail(code, value, problem)
  assert(value==nil and type(problem)=='table' and problem.code==code,
    problem and problem.code or 'expected '..code)
end
local function rejected(value, problem)
  assert(value==nil and type(problem)=='table' and type(problem.code)=='string',
    'expected structured error')
end

local skills=std.new_skill_registry()
local tree={id='fixture:magic',label='Magic',skills={{id='ward',label='Ward'}}}
local provider=assert(skills.register(tree,{100},{points=1}))
local catalog=assert(std.new_project_rank_registry())
local hidden=assert(catalog.register({id='fixture:magic',label='Magic',visible=false},provider))
assert(catalog.get('fixture:magic')==hidden)
assert(#assert(catalog.list())==0)
assert(hidden.snapshot().id=='fixture:magic' and hidden.snapshot().visible==false)
fail('project_rank_hidden',hidden.describe_tree())
fail('project_rank_hidden',hidden.preview_purchase('ward'))
fail('project_rank_hidden',hidden.purchase('ward'))
fail('project_rank_hidden',catalog.purchase('fixture:magic','ward'))
fail('project_rank_not_found',catalog.purchase('fixture:missing','ward'))
fail('duplicate_project_rank',catalog.register({id='fixture:magic',label='Other',visible=true},provider))

assert(hidden.set_visible(true))
local authored={id='fixture:alpha',label='Alpha',visible=true}
local other_tree={id='fixture:other',label='Other',skills={{id='other',label='Other'}}}
local other=assert(skills.register(other_tree,{100},{points=1}))
local alpha=assert(catalog.register(authored,other))
authored.label='Changed'
local list=assert(catalog.list())
assert(#list==2 and list[1].id=='fixture:alpha' and list[1].label=='Alpha'
  and list[2].id=='fixture:magic')
list[1].label='mutated'
assert(catalog.list()[1].label=='Alpha')
local snap=assert(hidden.snapshot())
snap.skills.points=999
assert(hidden.snapshot().skills.points==1 and other.snapshot().skills.points==1)
local description=assert(hidden.describe_tree())
description.skills[1].label='mutated'
assert(hidden.describe_tree().skills[1].label=='Ward')
assert(hidden.preview_purchase('ward'))
assert(catalog.purchase('fixture:magic','ward'))
assert(provider.snapshot().skills.points==0 and provider.snapshot().skills.ranks.ward==1)
assert(other.snapshot().skills.points==1 and other.snapshot().skills.ranks.other==nil)
rejected(hidden.purchase('ward'))
assert(provider.snapshot().skills.points==0 and provider.snapshot().skills.ranks.ward==1)

-- Provider exceptions and yielding must not escape the dispatcher or strand it busy.
local mode='throw'
local inner,inner_error
local fake={
  snapshot=function()
    if mode=='throw' then error('fixture provider failure') end
    if mode=='yield' then coroutine.yield() end
    return {progression={level=1},skills={points=0,ranks={}},next_level=100}
  end,
  describe_tree=function() return {id='fixture:fake',skills={}} end,
  preview_unlock=function() return {rank=1} end,
  unlock=function()
    inner,inner_error=catalog.close()
    return {rank=1}
  end,
}
local bad=assert(catalog.register({id='fixture:fake',label='Fake',visible=true},fake))
local ok,value,problem=pcall(bad.snapshot)
assert(ok); rejected(value,problem)
mode='yield'
ok,value,problem=pcall(bad.snapshot)
assert(ok); rejected(value,problem)
mode='good'
assert(bad.snapshot().id=='fixture:fake')

-- A provider cannot mutate or close the registry during its dispatch.
assert(bad.purchase('anything'))
rejected(inner,inner_error)
assert(catalog.get('fixture:magic')==hidden)

-- Derived visibility tracks the same registered handle without a setter.
local visible, visibility_mode = false, 'normal'
local attempted, attempted_error
local dynamic=assert(catalog.register({id='fixture:dynamic',label='Dynamic',visible_when=function()
  if visibility_mode=='throw' then error('visibility failure') end
  if visibility_mode=='yield' then coroutine.yield() end
  if visibility_mode=='bad' then return 'yes' end
  if visibility_mode=='reenter' then attempted,attempted_error=hidden.set_visible(false) end
  return visible
end}, other))
assert(catalog.get('fixture:dynamic')==dynamic)
assert(dynamic.snapshot().visible==false)
fail('project_rank_hidden',dynamic.describe_tree())
fail('project_rank_visibility_derived',dynamic.set_visible(true))
assert(#catalog.list()==3)
visible=true
assert(catalog.get('fixture:dynamic')==dynamic and dynamic.snapshot().visible==true)
assert(dynamic.describe_tree() and dynamic.preview_purchase('other'))
assert(#catalog.list()==4)
visible=false
assert(dynamic.snapshot().visible==false and #catalog.list()==3)
fail('project_rank_hidden',dynamic.purchase('other'))
for _,m in ipairs({'throw','yield','bad'}) do
  visibility_mode=m
  fail('project_rank_visibility_failed',dynamic.snapshot())
  fail('project_rank_visibility_failed',catalog.list())
  fail('project_rank_visibility_failed',dynamic.describe_tree())
end
visibility_mode='reenter'
assert(dynamic.snapshot().visible==false)
fail('project_rank_registry_busy',attempted,attempted_error)
assert(hidden.snapshot().visible==true)
visibility_mode='normal'
assert(hidden.set_visible(false) and hidden.snapshot().visible==false)
assert(hidden.set_visible(true) and hidden.snapshot().visible==true)
assert(dynamic.close())

-- Both rank XP views use an explicit setter and the same live provider state.
do
  local xp_skills=std.new_skill_registry()
  local xp=assert(xp_skills.register({id='fixture:xp',label='XP',skills={{id='spark',label='Spark'}}},{100},{points=0}))
  local ranks=std.new_project_rank_registry()
  local shown=false
  local rank=assert(ranks.register({id='fixture:xp',label='XP',visible_when=function() return shown end},xp))
  rejected(rank.bind_xp_visibility({'one','two'}))
  rejected(rank.bind_xp_bar({'one','two'}))
  local paths={'one','two','three','four'}
  local fills,visibility={},{}
  local fail_second=true
  local bar=assert(rank.bind_xp_bar(paths,function(path,value)
    fills[#fills+1]={path,value}
    if fail_second and path=='two' then return nil,{code='not_ready',retryable=true} end
    return true
  end))
  local visible=assert(rank.bind_xp_visibility(paths,function(path,value)
    assert(type(value)=='boolean')
    visibility[#visibility+1]={path,value}; return true
  end))
  paths[1]='mutated'
  fail('project_rank_hidden',bar.refresh())
  fail('project_rank_hidden',visible.refresh())
  assert(#fills==0 and #visibility==0)
  shown=true
  fail('not_ready',bar.refresh())
  assert(#fills==2 and fills[1][1]=='one' and fills[1][2]==0)
  fail_second=false
  assert(bar.refresh()==3 and #fills==5 and bar.refresh()==0)
  assert(visible.refresh()==4 and visible.refresh()==0)
  assert(xp.grant_xp(35))
  assert(bar.refresh()==2 and fills[6][1]=='one' and fills[6][2]==1
    and fills[7][1]=='two' and math.abs(fills[7][2]-0.4)<1e-9)
  assert(visible.refresh()==1 and visibility[5][1]=='one' and visibility[5][2]==true)
  assert(bar.refresh()==0 and visible.refresh()==0)
  shown=false
  local old_fills,old_visibility=#fills,#visibility
  assert(xp.grant_xp(20))
  fail('project_rank_hidden',bar.refresh())
  fail('project_rank_hidden',visible.refresh())
  assert(#fills==old_fills and #visibility==old_visibility)
  shown=true
  assert(bar.refresh()==2 and visible.refresh()==1)
  assert(bar.invalidate() and bar.refresh()==4)
  assert(visible.invalidate() and visible.refresh()==4)
  assert(rank.close())
  fail('project_rank_closed',bar.refresh())
  fail('project_rank_closed',visible.refresh())
  ranks.close(); xp_skills.close()
end

assert(alpha.close())
assert(catalog.get('fixture:alpha')==nil)
rejected(alpha.snapshot())
assert(catalog.close())
rejected(hidden.snapshot())
rejected(bad.purchase('anything'))
assert(skills.close())
print('PASS project rank registry')
