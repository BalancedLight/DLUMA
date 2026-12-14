-- Authored skill definitions, progression and action dispatch.
local context=...
local exports={}
local error_of,finite=context.error_of,context.finite
local skill_plain_table,skill_call=context.skill_plain_table,context.skill_call
local hud=context.hud
local shape,list_size,id,text,bounded_integer=context.shape,context.list_size,context.id,context.text,context.bounded_integer

local tree_keys={id=true,label=true,skills=true,skill_sets=true}
local skill_set_keys={id=true,skills=true}
local node_keys={id=true,label=true,description=true,icon=true,cost=true,max_rank=true,requires=true,action=true}
local function invalid(code,message,name)
  return error_of(code,message,'std.skill_tree',nil,name)
end
local function skill_nodes(tree)
  local nodes={}
  local function append(list)
    local count=list_size(list,128)
    if count==nil or #nodes+count>128 then return false end
    for i=1,count do nodes[#nodes+1]=list[i] end
    return true,count
  end
  if tree.skills~=nil and not append(tree.skills) then
    return invalid('invalid_skill_tree','expected a dense list of at most 128 inline skills',tree.id)
  end
  if tree.skill_sets~=nil then
    local count=list_size(tree.skill_sets,32)
    if count==nil then
      return invalid('invalid_skill_set','expected a dense list of at most 32 skill sets',tree.id)
    end
    local seen={}
    for i=1,count do
      local set=tree.skill_sets[i]
      if not shape(set,skill_set_keys) or not id(set.id,true) then
        return invalid('invalid_skill_set','expected a namespaced ID and a dense skill list',tree.id)
      end
      if seen[set.id] then
        return invalid('duplicate_skill_set','skill set ID is already used in this tree',set.id)
      end
      seen[set.id]=true
      local ok,size=append(set.skills)
      if not ok or size==0 then
        return invalid('invalid_skill_set','expected a nonempty dense set; the whole tree may contain at most 128 skills',set.id)
      end
    end
  end
  if #nodes==0 then return invalid('invalid_skill_tree','expected 1-128 skills',tree.id) end
  return nodes
end
local function compile(tree)
  if not shape(tree,tree_keys) or not id(tree.id,true) or not text(tree.label,128) then
    return invalid('invalid_skill_tree','expected a namespaced tree ID, label and skills or skill sets')
  end
  local nodes,problem=skill_nodes(tree)
  if not nodes then return nil,problem end
  local n=#nodes
  local out={id=tree.id,label=tree.label,skills={}}
  local by={}
  for i=1,n do
    local v=nodes[i]
    if not shape(v,node_keys) or not id(v.id) or not text(v.label,128)
      or (v.description~=nil and not text(v.description,1024))
      or (v.icon~=nil and not text(v.icon,192))
      or (v.action~=nil and not id(v.action,true))
      or (v.cost~=nil and not bounded_integer(v.cost,0,10000))
      or (v.max_rank~=nil and not bounded_integer(v.max_rank,1,100)) then
      return invalid('invalid_skill','expected a valid skill definition',tree.id)
    end
    if by[v.id] then return invalid('duplicate_skill','skill ID is already used in this tree',v.id) end
    local requires={}
    if v.requires~=nil then
      local count=list_size(v.requires,32)
      if not count then return invalid('invalid_skill_requirement','expected at most 32 prerequisite IDs',v.id) end
      local seen={}
      for j=1,count do
        local need=v.requires[j]
        if not id(need) or seen[need] then
          return invalid('invalid_skill_requirement','invalid or duplicate prerequisite',v.id)
        end
        requires[j],seen[need]=need,true
      end
    end
    local node={id=v.id,label=v.label,description=v.description,icon=v.icon,
      cost=v.cost or 1,max_rank=v.max_rank or 1,requires=requires,action=v.action}
    by[v.id],out.skills[i]=node,node
  end
  local visiting,done={},{}
  local function visit(node)
    if done[node.id] then return true end
    if visiting[node.id] then return invalid('skill_dependency_cycle','prerequisites cannot form a cycle',node.id) end
    visiting[node.id]=true
    for _,key in ipairs(node.requires) do
      if not by[key] then return invalid('unknown_skill_requirement','prerequisite does not exist in this tree',node.id) end
      local ok,problem=visit(by[key])
      if not ok then return nil,problem end
    end
    visiting[node.id],done[node.id]=nil,true
    return true
  end
  for _,node in ipairs(out.skills) do
    local ok,problem=visit(node)
    if not ok then return nil,problem end
  end
  return out,by
end
function exports.compile_skill_tree(tree)
  local out,problem=compile(tree)
  if not out then return nil,problem end
  return out
end
local function copy_skill_ranks(compiled,by,ranks,points)
  if not bounded_integer(points,0,1000000000) or not skill_plain_table(ranks) then
    return invalid('invalid_skill_state','expected a plain rank map and nonnegative points',compiled.id)
  end
  local next_ranks={}
  for key,value in next,ranks do
    if not by[key] or not bounded_integer(value,0,by[key].max_rank) then
      return invalid('invalid_skill_state','rank does not match a skill in this tree',compiled.id)
    end
    if value>0 then next_ranks[key]=value end
  end
  for key in next,next_ranks do
    for _,need in ipairs(by[key].requires) do
      if not next_ranks[need] then
        return invalid('invalid_skill_state','existing rank is missing a prerequisite',key)
      end
    end
  end
  return next_ranks
end
local function next_skill_rank(node,ranks,points)
  local skill=node.id
  local old_rank=ranks[skill] or 0
  if old_rank>=node.max_rank then return invalid('skill_max_rank','skill is already at maximum rank',skill) end
  for _,need in ipairs(node.requires) do
    if not ranks[need] then return invalid('skill_prerequisite_missing','unlock the prerequisite first: '..need,skill) end
  end
  if points<node.cost then return invalid('skill_points_insufficient','not enough points',skill) end
  return old_rank+1
end
local function skill_plan(compiled,node,points,next_ranks,rank)
  next_ranks[node.id]=rank
  return {tree_id=compiled.id,skill_id=node.id,rank=rank,cost=node.cost,
    points=points-node.cost,ranks=next_ranks,action=node.action}
end
-- Return a proposed next state, not an unlock or a native action invocation.
function exports.plan_skill_unlock(tree,ranks,points,skill)
  local compiled,by=compile(tree)
  if not compiled then return nil,by end
  if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
  local next_ranks,issue=copy_skill_ranks(compiled,by,ranks,points)
  if not next_ranks then return nil,issue end
  local node=by[skill]
  local rank,failure=next_skill_rank(node,next_ranks,points)
  if not rank then return nil,failure end
  return skill_plan(compiled,node,points,next_ranks,rank)
end
-- Bind authored controls, not their native instances. The owner refreshes
-- after awarding XP and invalidates if the HUD rebuilds its controls.
function exports.bind_xp_meter(tree_id,paths,set_fill,visibility)
  local size=list_size(paths,128)
  if not size or size==0 or type(set_fill)~='function' then
    return invalid('invalid_skill_xp_bar','expected 1-128 authored control paths and a fill setter',tree_id)
  end
  local controls,seen={},{}
  for i=1,size do
    local path=paths[i]
    if type(path)~='string' or #path==0 or #path>255 or path:find('[%c]') or seen[path] then
      return invalid('invalid_skill_xp_bar','expected unique nonempty control paths',tree_id)
    end
    controls[i],seen[path]=path,true
  end
  local bar,applied,busy={},{},false
  function bar.invalidate()
    if busy then return invalid('skill_xp_bar_busy','this bar is already updating',tree_id) end
    applied={}
    return true
  end
  function bar.refresh(fraction)
    if busy then return invalid('skill_xp_bar_busy','this bar is already updating',tree_id) end
    if not finite(fraction) or fraction<0 or fraction>1 then
      return invalid('invalid_skill_xp_fraction','expected a fraction from 0 to 1',tree_id)
    end
    local fill=fraction*size
    local updates=0
    for i=1,size do
      local value=math.max(0,math.min(1,fill-i+1))
      if visibility then value=value>=0.5 end
      if applied[i]~=value then
        busy=true
        local called,ok,issue=skill_call(set_fill,controls[i],value)
        busy=false
        if not called or not ok then
          applied[i]=nil
          if called and issue then return nil,issue end
          return invalid('skill_xp_bar_update_failed','fill setter failed for '..controls[i],tree_id)
        end
        applied[i]=value
        updates=updates+1
      end
    end
    return updates
  end
  return bar
end

-- Banked XP is independent for each custom tree. No calls alter stock
-- progression or invent a native acquisition event.
function exports.new_skill_progression(tree,costs,saved)
  local compiled,issue=compile(tree)
  if not compiled then return nil,issue end
  local count=list_size(costs,99)
  if not count or count==0 then
    return invalid('invalid_skill_xp_curve','expected 1-99 next-level XP costs',compiled.id)
  end
  local curve={}
  local limit=1000000000
  for i=1,count do
    if not bounded_integer(costs[i],1,limit) then
      return invalid('invalid_skill_xp_curve','every level cost must be a positive bounded integer',compiled.id)
    end
    curve[i]=costs[i]
  end
  local level,xp=1,0
  if saved~=nil then
    if not shape(saved,{tree_id=true,level=true,xp=true}) or saved.tree_id~=compiled.id
      or not bounded_integer(saved.level,1,count+1) or not bounded_integer(saved.xp,0,limit) then
      return invalid('invalid_skill_progression_state','expected a snapshot for this tree and level range',compiled.id)
    end
    level,xp=saved.level,saved.xp
  end
  local progression={}
  local function snapshot()
    return {tree_id=compiled.id,level=level,xp=xp}
  end
  progression.snapshot=snapshot
  local function fraction()
    local required=curve[level]
    return required and math.min(xp/required,1) or 1
  end
  function progression.xp_segments(segment_count)
    if not bounded_integer(segment_count,1,128) then
      return invalid('invalid_skill_xp_segments','expected 1-128 authored XP bar segments',compiled.id)
    end
    local fill=fraction()*segment_count
    local pieces={}
    for i=1,segment_count do pieces[i]=math.max(0,math.min(1,fill-i+1)) end
    return pieces
  end
  local function bind_xp_bar(paths,set_fill,visibility)
    local meter,problem=exports.bind_xp_meter(compiled.id,paths,set_fill,visibility)
    if not meter then return nil,problem end
    return {invalidate=meter.invalidate,refresh=function() return meter.refresh(fraction()) end}
  end
  function progression.bind_xp_bar(paths,set_opacity)
    return bind_xp_bar(paths,set_opacity,false)
  end
  function progression.bind_xp_visibility(paths,set_visible)
    if set_visible==nil then
      set_visible=function(path,visible) return (visible and hud.show or hud.hide)(path) end
    end
    return bind_xp_bar(paths,set_visible,true)
  end
  function progression.next_level()
    local required=curve[level]
    return {level=level,max_level=count+1,at_max=required==nil,
      next_level=required and level+1 or nil,required_xp=required or 0,
      remaining_xp=required and math.max(required-xp,0) or 0,fraction=fraction()}
  end
  function progression.grant_xp(amount,auto_level)
    if not bounded_integer(amount,0,limit) or (auto_level~=nil and type(auto_level)~='boolean') then
      return invalid('invalid_skill_xp_amount','expected bounded nonnegative XP and optional boolean auto-level',compiled.id)
    end
    if amount>limit-xp then
      return invalid('skill_xp_overflow','grant would exceed the XP bank limit',compiled.id)
    end
    xp=xp+amount
    if auto_level then
      while curve[level] and xp>=curve[level] do
        xp=xp-curve[level]
        level=level+1
      end
    end
    return snapshot()
  end
  function progression.remove_xp(amount)
    if not bounded_integer(amount,0,limit) then
      return invalid('invalid_skill_xp_amount','expected bounded nonnegative XP',compiled.id)
    end
    xp=math.max(xp-amount,0)
    return snapshot()
  end
  function progression.level_up()
    local required=curve[level]
    if not required then return invalid('skill_level_capped','this tree is at its level cap',compiled.id) end
    if xp<required then return invalid('skill_xp_insufficient','not enough XP for the next level',compiled.id) end
    xp=xp-required
    level=level+1
    return snapshot()
  end
  return progression
end
-- A caller-fed observer for one skill. Observations do not mutate native
-- state, charge points, or prove a purchase. A gap or reload is a baseline,
-- never a reason to synthesize events for ranks we did not observe.
function exports.new_skill_rank_watcher(skill,max_rank,callback)
  if not id(skill) or not bounded_integer(max_rank,1,100) or type(callback)~='function' then
    return invalid('invalid_skill_observer','expected a skill ID, maximum rank and Lua callback')
  end
  local generation,rank=nil,nil
  local busy,closed=false,false
  local watch={}
  function watch.sample(next_generation,next_rank)
    if closed then return invalid('skill_observer_closed','this skill observer is closed',skill) end
    if busy then return invalid('skill_observer_busy','a skill observer callback is already running',skill) end
    if not bounded_integer(next_generation,1,9007199254740991)
      or not bounded_integer(next_rank,0,max_rank) then
      return invalid('invalid_skill_observation','expected a map generation and in-range rank',skill)
    end
    if generation and next_generation<generation then
      return invalid('stale_skill_observation','sample belongs to an older map generation',skill)
    end
    local previous=rank
    local same_generation=generation==next_generation
    generation,rank=next_generation,next_rank
    local kind=not same_generation and 'baseline'
      or rank==previous and 'unchanged'
      or rank<previous and 'reset'
      or rank>previous+1 and 'resync'
      or 'advanced'
    if kind=='advanced' then
      -- Consume before dispatch: a handler may already have performed an
      -- effect before raising, so an identical sample must never retry it.
      busy=true
      local ok=skill_call(callback,{kind=kind,skill_id=skill,generation=generation,
        previous_rank=previous,rank=rank})
      busy=false
      if not ok then return invalid('skill_observer_failed','skill observer callback raised an error',skill) end
    end
    return {kind=kind,skill_id=skill,generation=generation,rank=rank,
      previous_rank=same_generation and previous or nil}
  end
  function watch.close()
    if busy then return invalid('skill_observer_busy','a skill observer callback is already running',skill) end
    closed,callback=true,nil
    return true
  end
  return watch
end
-- A session belongs to the Lua mod that creates and holds it. Only a
-- registered function can be dispatched; IDs are never evaluated as code.
function exports.new_skill_session(tree,ranks,points)
  local compiled,by=compile(tree)
  if not compiled then return nil,by end
  local owned,problem=copy_skill_ranks(compiled,by,ranks,points)
  if not owned then return nil,problem end
  local handlers,actions,disabled,overrides,use_handlers={},{},{},{},{}
  local closed,busy=false,false
  for _,node in ipairs(compiled.skills) do
    if node.action then actions[node.action]=true end
  end
  local function available()
    if closed then return invalid('skill_session_closed','this skill session is closed',compiled.id) end
    if busy then return invalid('skill_session_busy','a skill action is already running',compiled.id) end
    return true
  end
  local session={}
  local function snapshot()
    local copy={}
    for key,rank in next,owned do copy[key]=rank end
    return {tree_id=compiled.id,points=points,ranks=copy}
  end
  session.snapshot=snapshot
  -- A mod can award spendable custom points without rebuilding the session.
  function session.grant_points(amount)
    local ok,issue=available()
    if not ok then return nil,issue end
    local limit=1000000000
    if not bounded_integer(amount,0,limit) then
      return invalid('invalid_skill_points_amount','expected bounded nonnegative skill points',compiled.id)
    end
    if amount>limit-points then
      return invalid('skill_points_overflow','grant would exceed the custom skill point limit',compiled.id)
    end
    points=points+amount
    return snapshot()
  end
  -- Session switches are transient and never change purchased rank or points.
  function session.list_skills(owned_only)
    local ok,issue=available()
    if not ok then return nil,issue end
    if owned_only~=nil and type(owned_only)~='boolean' then
      return invalid('invalid_skill_list_filter','expected an optional boolean owned-only filter',compiled.id)
    end
    local result={}
    for _,node in ipairs(compiled.skills) do
      local rank=owned[node.id] or 0
      if not owned_only or rank>0 then
        local enabled=not disabled[node.id]
        result[#result+1]={id=node.id,label=node.label,rank=rank,max_rank=node.max_rank,
          enabled=enabled,active=enabled and rank>0}
      end
    end
    return result
  end
  function session.set_enabled(skill,enabled)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
    if type(enabled)~='boolean' then
      return invalid('invalid_skill_enabled_state','expected true or false',skill)
    end
    disabled[skill]=not enabled or nil
    return true
  end
  function session.bind_action(action,handler)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(action,true) or not actions[action] or type(handler)~='function' then
      return invalid('invalid_skill_action','expected an action declared by this tree and a Lua function',compiled.id)
    end
    if handlers[action] then return invalid('duplicate_skill_action','action is already bound',action) end
    handlers[action]=handler
    return true
  end
  function session.unbind_action(action)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(action,true) or not actions[action] then
      return invalid('invalid_skill_action','expected an action declared by this tree',compiled.id)
    end
    handlers[action]=nil
    return true
  end
  -- Replace the unlock callback for one custom node, not its shared action.
  function session.set_unlock_handler(skill,handler)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
    if handler~=nil and type(handler)~='function' then
      return invalid('invalid_skill_action','expected a Lua function or nil to restore the default',skill)
    end
    overrides[skill]=handler
    return true
  end
  -- A use handler runs only for a learned, enabled custom skill and does not purchase it.
  function session.set_use_handler(skill,handler)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
    if handler~=nil and type(handler)~='function' then
      return invalid('invalid_skill_use_handler','expected a Lua function or nil',skill)
    end
    use_handlers[skill]=handler
    return true
  end
  function session.use_skill(skill)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
    if disabled[skill] then return invalid('skill_disabled','this custom skill is disabled for this session',skill) end
    local rank=owned[skill]
    if not rank then return invalid('skill_not_owned','unlock this custom skill before using it',skill) end
    local handler=use_handlers[skill]
    if not handler then return invalid('skill_use_missing','bind a use handler for this custom skill',skill) end
    busy=true
    local ran,outcome=skill_call(handler,{tree_id=compiled.id,skill_id=skill,rank=rank})
    busy=false
    if not ran then return invalid('skill_use_failed','the custom skill use handler raised an error',skill) end
    if outcome==false then return invalid('skill_use_rejected','the custom skill use handler declined this use',skill) end
    return {tree_id=compiled.id,skill_id=skill,rank=rank}
  end
  local function unlock_terms(node)
    local skill=node.id
    if disabled[skill] then
      return invalid('skill_disabled','this custom skill is disabled for this session',skill)
    end
    local rank,failure=next_skill_rank(node,owned,points)
    if not rank then return nil,failure end
    local handler=overrides[skill] or (node.action and handlers[node.action])
    if node.action and not handler then
      return invalid('skill_action_missing','bind this skill action before unlocking it',node.action)
    end
    return rank,handler
  end
  local function propose(skill)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
    local node=by[skill]
    local rank,handler=unlock_terms(node)
    if not rank then return nil,handler end
    return skill_plan(compiled,node,points,snapshot().ranks,rank),handler
  end
  function session.preview_unlock(skill)
    local plan,issue=propose(skill)
    if not plan then return nil,issue end
    return plan
  end
  -- A copied presentation snapshot for authored custom-tree controls.
  function session.describe_tree()
    local ok,issue=available()
    if not ok then return nil,issue end
    local result={id=compiled.id,label=compiled.label,points=points,skills={}}
    for _,node in ipairs(compiled.skills) do
      local rank=owned[node.id] or 0
      local enabled=not disabled[node.id]
      local requirements={}
      for i,need in ipairs(node.requires) do requirements[i]=need end
      local next_rank,reason=unlock_terms(node)
      result.skills[#result.skills+1]={id=node.id,label=node.label,
        description=node.description,icon=node.icon,cost=node.cost,max_rank=node.max_rank,
        requires=requirements,rank=rank,enabled=enabled,active=enabled and rank>0,
        can_unlock=next_rank~=nil,reason=not next_rank and reason.code or nil}
    end
    return result
  end
  function session.unlock(skill)
    local plan,handler=propose(skill)
    if not plan then return nil,handler end
    if handler then
      local target=plan.action or skill
      busy=true
      local ran,outcome=skill_call(handler,{tree_id=plan.tree_id,skill_id=plan.skill_id,
        previous_rank=plan.rank-1,rank=plan.rank,cost=plan.cost,action=plan.action})
      busy=false
      if not ran then return invalid('skill_action_failed','the skill action raised an error',target) end
      if outcome==false then return invalid('skill_action_rejected','the skill action declined this unlock',target) end
    end
    owned,points=plan.ranks,plan.points
    plan.ranks=snapshot().ranks
    return plan
  end
  function session.close()
    if closed then return true end
    local ok,issue=available()
    if not ok then return nil,issue end
    closed,handlers,overrides,use_handlers=true,{},{},{}
    return true
  end
  return session
end
-- Encode one mod-owned checkpoint payload, never a native save format.
local function bad_save()
  return invalid('invalid_skill_save','expected consistent custom tree XP, points and skill ranks')
end
local function checked_save(tree,costs,progress,skills)
  if not shape(skills,{tree_id=true,points=true,ranks=true}) then return bad_save() end
  local progression=exports.new_skill_progression(tree,costs,progress)
  if not progression or progress==nil then return bad_save() end
  local xp=progression.snapshot()
  if skills.tree_id~=xp.tree_id then return bad_save() end
  local session=exports.new_skill_session(tree,skills.ranks,skills.points)
  if not session then return bad_save() end
  return {progression=xp,skills=session.snapshot()}
end
function exports.encode_skill_save(tree,costs,progress,skills)
  local checked,issue=checked_save(tree,costs,progress,skills)
  if not checked then return nil,issue end
  local xp,rank_state=checked.progression,checked.skills
  local keys={}
  for key in next,rank_state.ranks do keys[#keys+1]=key end
  table.sort(keys)
  local chunks={string.format('DLS1\n%s\n%d:%d:%d:%d\n',xp.tree_id,xp.level,xp.xp,rank_state.points,#keys)}
  for _,key in ipairs(keys) do
    chunks[#chunks+1]=string.format('%s=%d\n',key,rank_state.ranks[key])
  end
  local result=table.concat(chunks)
  if #result>1024 then
    return invalid('skill_save_too_large','combined custom skill record exceeds one 1024-byte progress payload',xp.tree_id)
  end
  return result
end
function exports.decode_skill_save(tree,costs,data)
  if type(data)~='string' or #data>1024 then return bad_save() end
  local version=data:match('^DLS([0-9]+)\n')
  if version and version~='1' then
    return invalid('unsupported_skill_save_version','this custom skill record uses another format')
  end
  local first,last,tree_id,level,xp,points,count=data:find('^DLS1\n([^\n]+)\n(%d+):(%d+):(%d+):(%d+)\n')
  if not first or not id(tree_id,true) or #level>3 or #xp>10 or #points>10 or #count>3 then
    return bad_save()
  end
  local ranks,pos={},last+1
  for i=1,tonumber(count) do
    local start,stop,key,rank=data:find('^([A-Za-z0-9_.%-]+)=(%d+)\n',pos)
    if not start or not id(key) or ranks[key] or #rank>3 or tonumber(rank)==0 then
      return bad_save()
    end
    ranks[key],pos=tonumber(rank),stop+1
  end
  if pos~=#data+1 then return bad_save() end
  return checked_save(tree,costs,{tree_id=tree_id,level=tonumber(level),xp=tonumber(xp)},
    {tree_id=tree_id,points=tonumber(points),ranks=ranks})
end

-- Each registry is held by one Lua owner and contains independent trees.
function exports.new_skill_registry()
  local entries,closed,registry_busy={},false,false
  local registry={}
  function registry.register(tree,costs,options)
    if closed then return invalid('skill_registry_closed','this skill registry is closed') end
    if registry_busy then return invalid('skill_registry_busy','this skill registry is processing a callback') end
    if options==nil then options={} end
    if not shape(options,{ranks=true,points=true,points_per_level=true,saved=true}) then
      return invalid('invalid_skill_registry_options','expected skill registry options')
    end
    local compiled,issue=compile(tree)
    if not compiled then return nil,issue end
    if entries[compiled.id] then return invalid('duplicate_skill_tree','tree is already registered',compiled.id) end
    local count=0
    for _ in next,entries do count=count+1 end
    if count>=128 then return invalid('skill_registry_full','registry holds at most 128 trees',compiled.id) end
    local per_level=options.points_per_level
    if per_level==nil then per_level=1 end
    if not bounded_integer(per_level,0,1000000000) then
      return invalid('invalid_skill_points_amount','expected bounded nonnegative points per level',compiled.id)
    end
    if options.saved~=nil and (options.ranks~=nil or options.points~=nil) then
      return invalid('invalid_skill_registry_options','saved state cannot be combined with ranks or points',compiled.id)
    end
    local saved
    if options.saved~=nil then
      saved,issue=exports.decode_skill_save(compiled,costs,options.saved)
      if not saved then return nil,issue end
    end
    local curve={}
    local n=list_size(costs,99)
    if n then for i=1,n do curve[i]=costs[i] end end
    local progression
    progression,issue=exports.new_skill_progression(compiled,costs,saved and saved.progression)
    if not progression then return nil,issue end
    local session
    local initial_ranks=options.ranks
    local initial_points=options.points
    if saved then initial_ranks,initial_points=saved.skills.ranks,saved.skills.points end
    if initial_ranks==nil then initial_ranks={} end
    if initial_points==nil then initial_points=0 end
    session,issue=exports.new_skill_session(compiled,initial_ranks,initial_points)
    if not session then return nil,issue end
    local handle,handlers,listeners={}, {}, {}
    local next_token,listener_count=0,0
    local busy,ended=false,false
    local function available()
      if ended then return invalid('skill_registry_handle_closed','this skill tree is closed',compiled.id) end
      if busy or registry_busy then return invalid('skill_registry_busy','this skill registry is processing a callback',compiled.id) end
      return true
    end
    local function snapshot()
      return {progression=progression.snapshot(),skills=session.snapshot(),next_level=progression.next_level()}
    end
    function handle.snapshot()
      if ended then return invalid('skill_registry_handle_closed','this skill tree is closed',compiled.id) end
      return snapshot()
    end
    local function notify(kind,skill,enabled)
      for slot=1,32 do
        local listener=listeners[slot]
        if listener then
          local ok=skill_call(listener.callback,{kind=kind,tree_id=compiled.id,skill_id=skill,
            enabled=enabled,snapshot=snapshot()})
          if ok then
            listener.failed=nil
          elseif not listener.failed then
            listener.failed=true
            if type(dluma.log)=='function' then
              skill_call(dluma.log,'warn',('skill_change_listener_failed tree=%s event=%s token=%d')
                :format(compiled.id,kind,listener.token))
            end
          end
        end
      end
    end
    local function award(amount)
      local before=progression.snapshot()
      local preview,problem=exports.new_skill_progression(compiled,curve,before)
      if not preview then return nil,problem end
      local after
      after,problem=preview.grant_xp(amount,true)
      if not after then return nil,problem end
      local points=(after.level-before.level)*per_level
      if points>1000000000-session.snapshot().points then
        return invalid('skill_points_overflow','level awards would exceed the custom skill point limit',compiled.id)
      end
      progression.grant_xp(amount,true)
      session.grant_points(points)
      return true
    end
    function handle.grant_xp(amount)
      local ok,problem=available()
      if not ok then return nil,problem end
      local before=progression.snapshot()
      busy,registry_busy=true,true
      ok,problem=award(amount)
      local after=progression.snapshot()
      if ok and (after.level~=before.level or after.xp~=before.xp) then notify('xp',nil) end
      busy,registry_busy=false,false
      if not ok then return nil,problem end
      return snapshot()
    end
    function handle.use_skill(skill)
      local ok,problem=available()
      if not ok then return nil,problem end
      busy,registry_busy=true,true
      local earned=nil
      local callback=handlers[skill]
      if callback then
        session.set_use_handler(skill,function(event)
          earned=callback(event)
          return earned
        end)
      end
      local result
      result,problem=session.use_skill(skill)
      if result then
        if earned==nil or earned==true then earned=0 end
        if not bounded_integer(earned,0,1000000000) then
          result,problem=invalid('invalid_skill_use_xp','skill use must return nonnegative integer XP, true, nil or false',skill)
        else
          ok,problem=award(earned)
          if not ok then result=nil end
        end
      end
      if result then result.xp_awarded=earned; notify('use',skill) end
      busy,registry_busy=false,false
      if not result then return nil,problem end
      return result
    end
    function handle.unlock(skill)
      local ok,problem=available()
      if not ok then return nil,problem end
      busy,registry_busy=true,true
      local result
      result,problem=session.unlock(skill)
      if result then notify('unlock',skill) end
      busy,registry_busy=false,false
      return result,problem
    end
    function handle.set_enabled(skill,enabled)
      local ok,problem=available()
      if not ok then return nil,problem end
      local before=session.list_skills()
      ok,problem=session.set_enabled(skill,enabled)
      if not ok then return nil,problem end
      for _,node in ipairs(before) do
        if node.id==skill and node.enabled~=enabled then
          busy,registry_busy=true,true; notify('enabled',skill,enabled); busy,registry_busy=false,false; break
        end
      end
      return true
    end
    function handle.set_use_handler(skill,callback)
      local ok,problem=available()
      if not ok then return nil,problem end
      ok,problem=session.set_use_handler(skill,callback)
      if ok then handlers[skill]=callback end
      return ok,problem
    end
    for _,method in ipairs({'describe_tree','preview_unlock','bind_action','unbind_action','set_unlock_handler'}) do
      handle[method]=function(...)
        local ok,problem=available()
        if not ok then return nil,problem end
        return session[method](...)
      end
    end
    function handle.bind_xp_visibility(paths,set_visible)
      local ok,problem=available()
      if not ok then return nil,problem end
      local bar
      bar,problem=progression.bind_xp_visibility(paths,set_visible)
      if not bar then return nil,problem end
      local bound={}
      function bound.invalidate()
        local ready,issue=available()
        if not ready then return nil,issue end
        return bar.invalidate()
      end
      function bound.refresh()
        local ready,issue=available()
        if not ready then return nil,issue end
        busy,registry_busy=true,true
        local result
        result,issue=bar.refresh()
        busy,registry_busy=false,false
        return result,issue
      end
      return bound
    end
    function handle.on_change(callback)
      local ok,problem=available()
      if not ok then return nil,problem end
      if type(callback)~='function' then return invalid('invalid_skill_listener','expected a Lua function',compiled.id) end
      if listener_count>=32 then return invalid('skill_listener_limit','at most 32 listeners are allowed',compiled.id) end
      if next_token>=1000000000 then return invalid('skill_listener_limit','listener token limit reached',compiled.id) end
      next_token=next_token+1
      for slot=1,32 do
        if not listeners[slot] then listeners[slot]={token=next_token,callback=callback}; break end
      end
      listener_count=listener_count+1
      return next_token
    end
    function handle.off_change(token)
      local ok,problem=available()
      if not ok then return nil,problem end
      if not bounded_integer(token,1,1000000000) then return invalid('invalid_skill_listener','expected a listener token',compiled.id) end
      for slot=1,32 do
        if listeners[slot] and listeners[slot].token==token then
          listeners[slot]=nil; listener_count=listener_count-1; return true
        end
      end
      return false
    end
    function handle.save()
      if ended then return invalid('skill_registry_handle_closed','this skill tree is closed',compiled.id) end
      return exports.encode_skill_save(compiled,curve,progression.snapshot(),session.snapshot())
    end
    function handle.close()
      if ended then return true end
      local ok,problem=available()
      if not ok then return nil,problem end
      session.close(); ended=true; handlers={}; listeners={}; entries[compiled.id]=nil
      return true
    end
    entries[compiled.id]=handle
    return handle
  end
  function registry.get(tree_id)
    if closed then return invalid('skill_registry_closed','this skill registry is closed') end
    if not id(tree_id,true) then return invalid('invalid_skill_tree','expected a namespaced tree ID') end
    return entries[tree_id]
  end
  function registry.close()
    if closed then return true end
    if registry_busy then return invalid('skill_registry_busy','this skill registry is processing a callback') end
    for _,entry in next,entries do
      local ok,problem=entry.close()
      if not ok then return nil,problem end
    end
    closed=true
    return true
  end
  return registry
end

return exports
