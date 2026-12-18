local std
if dluma and dluma.std then
  std=dluma.std
else
  dluma={hud={},_source_fingerprint=function() return 7 end}
  std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
end
local function fails(code, value, issue)
  assert(value==nil and issue and issue.code==code, issue and issue.code or 'unexpected success')
end
local basics={id='example:basics',skills={{id='start',label='Start'}}}
local craft={id='example:craft',label='Craft',skill_sets={basics,
  {id='example:advanced',skills={{id='finish',label='Finish',requires={'start'}}}}}}
local scout={id='example:scout',label='Scout',
  skills={{id='spot',label='Spot'}},skill_sets={basics}}
local compiled=assert(std.compile_skill_tree(scout))
assert(compiled.skills[1].id=='spot' and compiled.skills[2].id=='start')
assert(compiled.skill_sets==nil and std.compile_skill_tree(compiled).skills[2].id=='start')
local registry=std.new_skill_registry()
local source=assert(registry.register(craft,{100},{points=2}))
local other=assert(registry.register(scout,{50},{points=1}))
basics.skills[1].label='changed'
assert(source.describe_tree().skills[1].label=='Start')
assert(other.describe_tree().skills[2].label=='Start')
local view=assert(std.new_project_rank_registry())
assert(view.register({id=craft.id,label=craft.label,visible=true},source))
assert(view.register({id=scout.id,label=scout.label,visible=true},other))
assert(#view.list()==2)
fails('skill_prerequisite_missing',view.purchase(craft.id,'finish'))
assert(view.purchase(craft.id,'start') and view.purchase(craft.id,'finish'))
assert(source.snapshot().skills.points==0 and other.snapshot().skills.points==1)
assert(other.snapshot().skills.ranks.start==nil)
local saved=assert(source.save())
assert(source.close())
local restored=assert(registry.register(craft,{100},{saved=saved}))
assert(restored.snapshot().skills.ranks.finish==1)
local function compile_sets(sets, inline)
  return std.compile_skill_tree({id='example:test',label='Test',skills=inline,skill_sets=sets})
end
fails('duplicate_skill_set',compile_sets({basics,basics}))
fails('duplicate_skill',compile_sets({basics},{{id='start',label='Duplicate'}}))
fails('invalid_skill_set',compile_sets({[2]=basics}))
fails('invalid_skill_set',compile_sets({{id='example:empty',skills={}}}))
fails('invalid_skill_set',compile_sets({{id='unqualified',skills=basics.skills}}))
fails('skill_dependency_cycle',compile_sets({
  {id='example:one',skills={{id='a',label='A',requires={'b'}}}},
  {id='example:two',skills={{id='b',label='B',requires={'a'}}}},
}))
fails('unknown_skill_requirement',compile_sets({
  {id='example:missing',skills={{id='a',label='A',requires={'missing'}}}},
}))
local edge={}
for i=1,128 do edge[i]={id='s'..i,label='Skill '..i} end
assert(#assert(compile_sets({{id='example:edge',skills=edge}})).skills==128)
fails('invalid_skill_set',compile_sets({{id='example:edge',skills=edge}},{{id='extra',label='Extra'}}))
if type(print)=='function' then print('PASS reusable skill sets and isolated rank catalog') end
