-- Project rank registration and confirmation for an optional view.
local context=...
local exports={}
local error_of,finite=context.error_of,context.finite
local skill_plain_table,skill_call=context.skill_plain_table,context.skill_call
local shape,list_size,id,text,bounded_integer=context.shape,context.list_size,context.id,context.text,context.bounded_integer

local project_rank_methods={'snapshot','describe_tree','preview_unlock','unlock'}
local project_rank_keys={id=true,label=true,visible=true,visible_when=true}

local function copy_project_rank_data(value)
  local remaining=8192
  local function copy(input,depth)
    local kind=type(input)
    if kind=='boolean' or (kind=='number' and finite(input)) or (kind=='string' and #input<=1024) then
      return input
    end
    if depth==0 or not skill_plain_table(input) then return nil end
    local result={}
    for key,item in next,input do
      remaining=remaining-1
      if remaining<0 or not ((type(key)=='string' and #key<=128) or bounded_integer(key,1,128)) then
        return nil
      end
      local child=copy(item,depth-1)
      if child==nil then return nil end
      result[key]=child
    end
    return result
  end
  return copy(value,6)
end

-- Presentation and purchase routing over author-owned skill state.
function exports.new_project_rank_registry()
  local registry,entries={},{}
  local count,closed,busy=0,false,false
  local function failure(code,message,name)
    return error_of(code,message,'std.project_rank',nil,name)
  end
  local function available()
    if closed then return failure('project_rank_registry_closed','the project rank registry is closed') end
    if busy then return failure('project_rank_registry_busy','a rank provider callback is already running') end
    return true
  end

  function registry.register(definition,provider)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not shape(definition,project_rank_keys) or not id(definition.id,true)
        or not text(definition.label,128) or utf8.len(definition.label)==nil
        or (definition.visible~=nil and type(definition.visible)~='boolean')
        or (definition.visible_when~=nil and (type(definition.visible_when)~='function' or definition.visible~=nil)) then
      return failure('invalid_project_rank','expected a namespaced rank ID, label and optional visibility policy')
    end
    local rank_id,label,visible=definition.id,definition.label,definition.visible==true
    local visible_when=definition.visible_when
    if entries[rank_id] then return failure('duplicate_project_rank','rank is already registered',rank_id) end
    if count>=128 then return failure('project_rank_registry_full','registry holds at most 128 ranks',rank_id) end
    if not skill_plain_table(provider) then
      return failure('invalid_project_rank_provider','expected an authored skill provider',rank_id)
    end
    local methods={}
    for _,name in ipairs(project_rank_methods) do
      if type(provider[name])~='function' then
        return failure('invalid_project_rank_provider','missing provider method '..name,rank_id)
      end
      methods[name]=provider[name]
    end

    local rank,retired={},false
    local function shown()
      if not visible_when then return visible end
      local usable,issue=available()
      if not usable then return nil,issue end
      busy=true
      local ok,value=skill_call(visible_when)
      busy=false
      if not ok or type(value)~='boolean' then
        return failure('project_rank_visibility_failed','the rank visibility callback must return a boolean synchronously',rank_id)
      end
      return value
    end
    local function ready(require_visible)
      if retired then return failure('project_rank_closed','the project rank is closed',rank_id) end
      local usable,problem=available()
      if not usable then return nil,problem end
      if require_visible then
        local is_visible,issue=shown()
        if is_visible==nil then return nil,issue end
        if not is_visible then return failure('project_rank_hidden','the project rank is hidden',rank_id) end
      end
      return true
    end
    local function call_provider(name,...)
      busy=true
      local ran,value,problem=skill_call(methods[name],...)
      busy=false
      if not ran then return failure('project_rank_provider_failed','the rank provider callback failed or yielded',rank_id) end
      if value==nil or value==false then
        local copied=copy_project_rank_data(problem)
        if type(copied)=='table' and type(copied.code)=='string' and copied.code~='' then return nil,copied end
      else
        local copied=copy_project_rank_data(value)
        if type(copied)=='table' then return copied end
      end
      return failure('invalid_project_rank_result','expected copied skill data or a structured provider error',rank_id)
    end

    function rank.snapshot()
      local ok,issue=ready(false)
      if not ok then return nil,issue end
      local state,problem=call_provider('snapshot')
      if not state then return nil,problem end
      if type(state.progression)~='table' or type(state.skills)~='table' then
        return failure('invalid_project_rank_result','expected progression and skill snapshots',rank_id)
      end
      local is_visible,visibility_issue=shown()
      if is_visible==nil then return nil,visibility_issue end
      return {id=rank_id,label=label,visible=is_visible,progression=state.progression,
        skills=state.skills,next_level=state.next_level}
    end
    local function bind_xp(paths,set_fill,visibility)
      local ok,issue=ready(false)
      if not ok then return nil,issue end
      local meter,problem=context.bind_xp_meter(rank_id,paths,set_fill,visibility)
      if not meter then return nil,problem end
      local binding={}
      function binding.invalidate()
        local usable,detail=ready(false)
        if not usable then return nil,detail end
        return meter.invalidate()
      end
      function binding.refresh()
        local usable,detail=ready(true)
        if not usable then return nil,detail end
        local state,snapshot_issue=call_provider('snapshot')
        if not state then return nil,snapshot_issue end
        local next_level=state.next_level
        if not skill_plain_table(next_level) then
          return failure('invalid_project_rank_result','expected next-level data to update the XP bar',rank_id)
        end
        busy=true
        local updates,update_issue=meter.refresh(next_level.fraction)
        busy=false
        return updates,update_issue
      end
      return binding
    end
    function rank.bind_xp_bar(paths,set_fill) return bind_xp(paths,set_fill,false) end
    function rank.bind_xp_visibility(paths,set_visible) return bind_xp(paths,set_visible,true) end
    function rank.describe_tree()
      local ok,issue=ready(true)
      if not ok then return nil,issue end
      return call_provider('describe_tree')
    end
    local function skill_action(method,skill)
      local ok,issue=ready(true)
      if not ok then return nil,issue end
      if not id(skill) then return failure('invalid_project_rank_skill','expected an authored skill ID',rank_id) end
      return call_provider(method,skill)
    end
    function rank.preview_purchase(skill) return skill_action('preview_unlock',skill) end
    function rank.purchase(skill) return skill_action('unlock',skill) end
    function rank.set_visible(value)
      local ok,issue=ready(false)
      if not ok then return nil,issue end
      if visible_when then
        return failure('project_rank_visibility_derived','the rank visibility comes from its callback',rank_id)
      end
      if type(value)~='boolean' then
        return failure('invalid_project_rank_visibility','expected boolean visibility',rank_id)
      end
      visible=value
      return true
    end
    function rank.close()
      if retired or closed then return true end
      local ok,issue=available()
      if not ok then return nil,issue end
      retired=true
      entries[rank_id]=nil
      count=count-1
      return true
    end
    entries[rank_id]={handle=rank,label=label,shown=shown}
    count=count+1
    return rank
  end

  function registry.list()
    if closed then return failure('project_rank_registry_closed','the project rank registry is closed') end
    local rows={}
    for rank_id,entry in next,entries do
      local visible,issue=entry.shown()
      if visible==nil then return nil,issue end
      if visible then rows[#rows+1]={id=rank_id,label=entry.label} end
    end
    table.sort(rows,function(left,right) return left.id<right.id end)
    return rows
  end
  function registry.get(rank_id)
    if closed then return failure('project_rank_registry_closed','the project rank registry is closed') end
    if not id(rank_id,true) then return failure('invalid_project_rank','expected a namespaced rank ID') end
    local entry=entries[rank_id]
    if entry then return entry.handle end
  end
  function registry.purchase(rank_id,skill)
    local rank,problem=registry.get(rank_id)
    if problem then return nil,problem end
    if not rank then return failure('project_rank_not_found','the project rank is not registered',rank_id) end
    return rank.purchase(skill)
  end
  function registry.close()
    if closed then return true end
    local ok,issue=available()
    if not ok then return nil,issue end
    closed,entries=true,{}
    return true
  end
  return registry
end

-- The host owns the screen and input. This adapter owns selection and purchase confirmation.
function exports.new_project_rank_menu(registry)
  local function failure(code,message,name)
    return error_of(code,message,'xui.project_rank_menu',nil,name)
  end
  if not skill_plain_table(registry) or type(registry.list)~='function'
      or type(registry.get)~='function' or type(registry.purchase)~='function' then
    return failure('invalid_project_rank_menu','expected a project rank registry')
  end
  local list,get,purchase=registry.list,registry.get,registry.purchase
  local menu,selected,pending={},nil,nil
  local busy,closed=false,false

  local function available()
    if closed then return failure('project_rank_menu_closed','the project rank menu is closed') end
    if busy then return failure('project_rank_menu_busy','a project rank menu callback is already running') end
    return true
  end
  local function call(callback,...)
    if type(callback)~='function' then
      return failure('invalid_project_rank_menu_data','expected an authored rank handle')
    end
    busy=true
    local ok,result,issue=skill_call(callback,...)
    busy=false
    if not ok then return failure('project_rank_menu_callback_failed','the project rank menu callback failed or yielded') end
    return result,issue
  end
  local function lookup(rank_id)
    if not id(rank_id,true) then return failure('invalid_project_rank','expected a namespaced rank ID') end
    local rank,issue=call(get,rank_id)
    if issue then return nil,issue end
    if not skill_plain_table(rank) then
      return failure('project_rank_not_found','the project rank is not registered',rank_id)
    end
    return rank
  end
  local function visible_state(rank,rank_id)
    local state,issue=call(rank.snapshot)
    if issue then return nil,issue end
    if not skill_plain_table(state) or state.id~=rank_id or not text(state.label,128)
        or type(state.visible)~='boolean' or not skill_plain_table(state.progression)
        or not bounded_integer(state.progression.level,1,100)
        or not bounded_integer(state.progression.xp,0,1000000000)
        or not skill_plain_table(state.skills) or not bounded_integer(state.skills.points,0,1000000000) then
      return failure('invalid_project_rank_menu_data','expected the selected rank and progression snapshot',rank_id)
    end
    if not state.visible then return failure('project_rank_hidden','the project rank is hidden',rank_id) end
    return state
  end
  local function preview(rank,skill)
    if not id(skill) then return failure('invalid_project_rank_skill','expected an authored skill ID') end
    local plan,issue=call(rank.preview_purchase,skill)
    if issue then return nil,issue end
    if not skill_plain_table(plan) or not id(plan.tree_id,true) or plan.skill_id~=skill
        or not bounded_integer(plan.rank,1,100) or not bounded_integer(plan.cost,0,10000)
        or not bounded_integer(plan.points,0,1000000000) or (plan.action~=nil and not id(plan.action,true))
        or (plan.revision~=nil and not bounded_integer(plan.revision,0,9007199254740991)) then
      return failure('invalid_project_rank_menu_data','expected a purchase plan for the selected skill',skill)
    end
    return plan
  end

  function menu.cards()
    local ok,issue=available()
    if not ok then return nil,issue end
    local ranks,problem=call(list)
    if problem then return nil,problem end
    if not list_size(ranks,128) then return failure('invalid_project_rank_menu_data','expected the visible rank list') end
    local cards,selection_found={},false
    for i,row in ipairs(ranks) do
      if not skill_plain_table(row) then return failure('invalid_project_rank_menu_data','expected an authored rank row') end
      local rank,lookup_issue=lookup(row.id)
      if not rank then return nil,lookup_issue end
      local state,state_issue=visible_state(rank,row.id)
      if not state then return nil,state_issue end
      if selected and row.id==selected.id and rank==selected.handle then selection_found=true end
      cards[i]={id=state.id,label=state.label,level=state.progression.level,xp=state.progression.xp,
        points=state.skills.points,next_level=state.next_level}
    end
    if not selection_found then selected,pending=nil,nil end
    return cards
  end

  local function describe(rank,rank_id)
    local state,state_issue=visible_state(rank,rank_id)
    if not state then return nil,state_issue end
    local tree,tree_issue=call(rank.describe_tree)
    if tree_issue then return nil,tree_issue end
    if not skill_plain_table(tree) or not skill_plain_table(tree.skills) or tree.points~=state.skills.points then
      return failure('invalid_project_rank_menu_data','expected current skill details',rank_id)
    end
    return {id=state.id,label=state.label,progression=state.progression,next_level=state.next_level,
      points=state.skills.points,skills=tree.skills}
  end

  function menu.select_rank(rank_id)
    local ok,issue=available()
    if not ok then return nil,issue end
    selected,pending=nil,nil
    local rank,problem=lookup(rank_id)
    if not rank then return nil,problem end
    local detail,describe_issue=describe(rank,rank_id)
    if not detail then return nil,describe_issue end
    selected={id=rank_id,handle=rank}
    return detail
  end

  function menu.details()
    local ok,issue=available()
    if not ok then return nil,issue end
    if not selected then return failure('project_rank_menu_no_selection','select a project rank before reading its details') end
    local rank,problem=lookup(selected.id)
    if not rank then return nil,problem end
    if rank~=selected.handle then
      return failure('stale_project_rank_selection','the selected rank registration changed',selected.id)
    end
    return describe(rank,selected.id)
  end

  function menu.preview_purchase(skill)
    local ok,issue=available()
    if not ok then return nil,issue end
    pending=nil
    if not selected then return failure('project_rank_menu_no_selection','select a project rank before previewing a purchase') end
    local plan,problem=preview(selected.handle,skill)
    if not plan then return nil,problem end
    local ticket={}
    pending={ticket=ticket,skill=skill,tree_id=plan.tree_id,rank=plan.rank,cost=plan.cost,
      points=plan.points,action=plan.action,revision=plan.revision}
    return plan,ticket
  end

  function menu.confirm(ticket)
    local ok,issue=available()
    if not ok then return nil,issue end
    if not pending or ticket~=pending.ticket then
      return failure('invalid_project_rank_menu_ticket','the purchase confirmation is no longer current')
    end
    local terms=pending
    pending=nil
    local rank,problem=lookup(selected.id)
    if not rank then return nil,problem end
    if rank~=selected.handle then
      return failure('stale_project_rank_selection','the selected rank registration changed',selected.id)
    end
    local plan,preview_issue=preview(rank,terms.skill)
    if not plan then return nil,preview_issue end
    if plan.tree_id~=terms.tree_id or plan.rank~=terms.rank or plan.cost~=terms.cost
        or plan.points~=terms.points or plan.action~=terms.action or plan.revision~=terms.revision then
      return failure('project_rank_purchase_changed','the purchase terms changed; preview the skill again',terms.skill)
    end
    return call(purchase,selected.id,terms.skill)
  end

  function menu.clear_selection()
    local ok,issue=available()
    if not ok then return nil,issue end
    selected,pending=nil,nil
    return true
  end
  function menu.close()
    if closed then return true end
    local ok,issue=available()
    if not ok then return nil,issue end
    closed,selected,pending=true,nil,nil
    return true
  end
  return menu
end

-- Bind a host-owned button to one project skill and its declared action.
function exports.new_project_purchase_button(registry,definition)
  local function failure(code,message)
    return error_of(code,message,'xui.project_purchase_button')
  end
  if not shape(definition,{rank_id=true,skill_id=true,action_id=true})
      or not id(definition.rank_id,true) or not id(definition.skill_id)
      or not id(definition.action_id,true) then
    return failure('invalid_project_purchase_button','expected a rank, skill and named action for the authored button')
  end
  local menu,issue=exports.new_project_rank_menu(registry)
  if not menu then return nil,issue end
  local rank_id,skill,action=definition.rank_id,definition.skill_id,definition.action_id
  local pending,closed=nil,false
  local button={}

  local function available()
    if closed then return failure('project_purchase_button_closed','the authored purchase button is closed') end
    return true
  end
  local function check_ticket(ticket)
    local ok,problem=available()
    if not ok then return nil,problem end
    if not pending or ticket~=pending then
      return failure('invalid_project_purchase_ticket','expected this button\'s current confirmation ticket')
    end
    return true
  end

  function button.open()
    local ok,problem=available()
    if not ok then return nil,problem end
    pending=nil
    local selected,select_issue=menu.select_rank(rank_id)
    if not selected then return nil,select_issue end
    local plan,ticket=menu.preview_purchase(skill)
    if not plan then return nil,ticket end
    if plan.action~=action then
      menu.clear_selection()
      return failure('project_purchase_action_mismatch','the selected skill does not declare the button\'s named action')
    end
    pending=ticket
    return plan,ticket
  end
  function button.accept(ticket)
    local ok,problem=check_ticket(ticket)
    if not ok then return nil,problem end
    pending=nil
    return menu.confirm(ticket)
  end
  function button.cancel(ticket)
    local ok,problem=check_ticket(ticket)
    if not ok then return nil,problem end
    pending=nil
    return menu.clear_selection()
  end
  function button.close()
    local ok,problem=menu.close()
    if not ok then return nil,problem end
    closed,pending=true,nil
    return true
  end
  return button
end

-- The native Skills owner supplies the view lifetime and the writes. This
-- binding handles only the authored entry and purchase control.
function exports.bind_project_rank_host(view,owner,controls)
  local function failure(code,message)
    return error_of(code,message,'xui.project_rank_host')
  end
  if not skill_plain_table(view) or not skill_plain_table(owner)
      or not shape(controls,{entry=true,purchase=true,return_focus=true})
      or not text(controls.entry,383) or not text(controls.purchase,383) or not text(controls.return_focus,383)
      or controls.entry==controls.purchase or controls.return_focus==controls.entry or controls.return_focus==controls.purchase then
    return failure('invalid_project_rank_host','expected a Skills view, a host and distinct authored control paths')
  end
  for _,method in ipairs({'project','select','back','open_purchase','accept_purchase','cancel_purchase','close'}) do
    if type(view[method])~='function' then return failure('invalid_project_rank_host','incomplete project Skills view') end
  end
  local read,apply,restore=owner.read_state,owner.apply,owner.restore
  if type(read)~='function' or type(apply)~='function' or type(restore)~='function' then
    return failure('invalid_project_rank_host','expected live owner state, apply and restore callbacks')
  end
  local entry,purchase,return_focus=controls.entry,controls.purchase,controls.return_focus
  local binding,generation,mounted,needs_cleanup,pending={},nil,false,false,nil
  local busy,closing,closed=false,false,false

  local function run(callback)
    if busy then return failure('project_rank_host_busy','the Skills host is already handling an event') end
    busy=true
    local ok,value,issue=skill_call(callback)
    busy=false
    if not ok then return failure('project_rank_host_callback_failed','the Skills host callback threw or yielded') end
    return value,issue
  end

  local function state()
    local current,issue=read()
    if not current then return nil,issue or {code='project_rank_host_not_ready'} end
    if not skill_plain_table(current) or not bounded_integer(current.generation,1,9007199254740991)
        or type(current.driver_visible)~='boolean' or (current.focus~=nil and not text(current.focus,383))
        or (current.confirmation_ticket~=nil and type(current.confirmation_ticket)~='table') then
      return failure('invalid_project_rank_host_state','expected the active Skills generation, Driver visibility and focus')
    end
    return current
  end

  local function active_state(require_mount)
    if closed or closing then return failure('project_rank_host_closed','the Skills host binding is closed') end
    if require_mount and not mounted then return failure('project_rank_host_not_ready','the Skills view has not been applied') end
    local current,issue=state()
    if not current then return nil,issue end
    if generation and current.generation~=generation then
      return failure('stale_project_rank_host','the live Skills owner changed')
    end
    if pending and current.confirmation_ticket~=pending then
      local ticket=pending
      pending=nil
      local cancelled,cancel_issue=view.cancel_purchase(ticket)
      if not cancelled then return nil,cancel_issue end
    end
    return current
  end

  local function owns_focus(current)
    return current.focus==entry or current.focus==purchase
      or (pending~=nil and current.confirmation_ticket==pending)
  end

  local function render(current,focus)
    local had_focus=owns_focus(current)
    local projection,issue=view.project(current.driver_visible)
    if not projection then return nil,issue end
    if not skill_plain_table(projection) or type(projection.entry_visible)~='boolean'
        or type(projection.details_visible)~='boolean' then
      return failure('invalid_project_rank_host_projection','expected authored entry and detail visibility')
    end
    if not projection.entry_visible or not projection.details_visible then pending=nil end
    if not projection.entry_visible and had_focus then focus=return_focus end
    generation,needs_cleanup=current.generation,true
    local ok
    ok,issue=apply(current.generation,projection,focus)
    if ok~=true then return nil,issue or {code='project_rank_host_apply_failed'} end
    mounted=true
    return projection
  end

  function binding.refresh()
    return run(function()
      local current,issue=active_state(false)
      if not current then return nil,issue end
      return render(current)
    end)
  end

  function binding.activate(control)
    if control~=entry and control~=purchase then return false end
    return run(function()
      local current,issue=active_state(true)
      if not current then return nil,issue end
      if current.focus~=control then return false end
      if control==purchase then
        if pending then return failure('project_rank_host_confirmation_active','the purchase confirmation is already active') end
        local plan,ticket=view.open_purchase()
        if not plan then return nil,ticket end
        if type(ticket)~='table' then
          return failure('invalid_project_rank_host_ticket','the purchase preview did not return a confirmation ticket')
        end
        pending=ticket
        return plan,ticket
      end
      local detail,select_issue=view.select()
      if not detail then return nil,select_issue end
      local applied,apply_issue=render(current,purchase)
      if not applied then view.back(); return nil,apply_issue end
      return detail
    end)
  end

  function binding.back()
    return run(function()
      local current,issue=active_state(true)
      if not current then return nil,issue end
      if current.focus~=purchase then return false end
      local ok,back_issue=view.back()
      if not ok then return nil,back_issue end
      pending=nil
      return render(current,entry)
    end)
  end

  local function refresh_after_purchase()
    local current,issue=active_state(true)
    if not current then return nil,issue end
    return render(current)
  end

  local function answer(action,ticket,reproject)
    return run(function()
      local current,issue=active_state(true)
      if not current then return nil,issue end
      if not pending or ticket~=pending or current.confirmation_ticket~=pending then
        return failure('invalid_project_rank_host_ticket','the purchase confirmation is no longer active')
      end
      pending=nil
      local result,action_issue=action(ticket)
      if not result or not reproject then return result,action_issue end

      -- The purchase is committed. A projection failure cannot make it retryable.
      local ran,_,render_issue=skill_call(refresh_after_purchase)
      if not ran then
        local _,problem=failure('project_rank_host_callback_failed','the Skills host could not redraw the committed purchase')
        return result,problem
      end
      return result,render_issue or action_issue
    end)
  end
  function binding.confirm(ticket) return answer(view.accept_purchase,ticket,true) end
  function binding.cancel(ticket) return answer(view.cancel_purchase,ticket) end

  function binding.close()
    if closed then return true end
    return run(function()
      closing=true
      local ok,issue=view.close()
      if not ok then return nil,issue end
      if needs_cleanup then
        local current,read_issue=state()
        if not current then return nil,read_issue end
        if current.generation==generation then
          ok,issue=restore(generation,owns_focus(current) and return_focus or nil)
          if ok~=true then return nil,issue or {code='project_rank_host_restore_failed'} end
        end
      end
      closed,pending=true,nil
      return true
    end)
  end
  return binding
end

return exports
