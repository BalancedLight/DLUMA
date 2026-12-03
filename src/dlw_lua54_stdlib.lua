local function error_of(code, message, capability, permission, object_name, retryable)
  return nil, { code=code, message=message, capability=capability or '', permission=permission or '', object_name=object_name or '', retryable=retryable == true }
end
local function finite(value) return type(value) == 'number' and value == value and value ~= math.huge and value ~= -math.huge end
local random_state = dluma._source_fingerprint() % 2147483647; if random_state == 0 then random_state=1 end
local rule_every = dluma._rule_every
local function random_unit() random_state=(random_state*1103515245+12345)%2147483648; return random_state/2147483648 end
local function predicate(value, name)
  if type(value) ~= 'function' then return nil, error_of('invalid_predicate', (name or 'predicate') .. ' must be a function', 'lua.runtime') end
  return value
end
local function run(predicate_fn)
  local ok, value, problem = pcall(predicate_fn)
  if not ok then return error_of('predicate_failed', tostring(value), 'lua.runtime', '', '', true) end
  if value == nil then return nil, problem or { code='predicate_failed', message='predicate returned nil', capability='lua.runtime', retryable=true } end
  if type(value) ~= 'boolean' then return error_of('invalid_predicate_result', 'predicate must return true, false, or nil, error', 'lua.runtime') end
  return value
end
local cond = {}
function cond.true_() return function() return true end end
function cond.false_() return function() return false end end
function cond.all(...)
  local values={...}; for i=1,#values do local _,e=predicate(values[i], 'all predicate'); if e then error(e.message, 2) end end
  return function() for i=1,#values do local v,e=run(values[i]); if v == nil then return nil,e end; if not v then return false end end; return true end
end
function cond.any(...)
  local values={...}; for i=1,#values do local _,e=predicate(values[i], 'any predicate'); if e then error(e.message, 2) end end
  return function() for i=1,#values do local v,e=run(values[i]); if v == nil then return nil,e end; if v then return true end end; return false end
end
function cond.not_(value)
  local fn,e=predicate(value); if not fn then error(e.message, 2) end
  return function() local v,problem=run(fn); if v == nil then return nil,problem end; return not v end
end
function cond.inside_sensor(name)
  if type(name) ~= 'string' or name == '' then error('inside_sensor requires an exact name', 2) end
  return function() local v,e=dluma.events.sensor.is_inside(name); if v == nil then return nil,e end; return v == true end
end
function cond.object_enabled(value)
  return function()
    local object,err=value,nil
    if type(value) == 'string' then object,err=dluma.world.find(value) end
    if not object then return nil,err end
    local enabled,problem=object:is_enabled(); if enabled == nil then return nil,problem end; return enabled == true
  end
end
local function health_fraction(value)
  if not finite(value) or value < 0 or value > 1 then error('health fraction must be finite and in 0..1', 3) end
end
local function player_ratio()
  local player,err=dluma.player.local_player(); if not player then return nil,err end
  local health,problem=player:health(); if health == nil then return nil,problem end
  local maximum,maximum_problem=player:max_health(); if maximum == nil then return nil,maximum_problem end
  if not finite(maximum) or maximum <= 0 then return error_of('invalid_max_health','player maximum health is invalid','player.vitals','player.read') end
  return health/maximum
end
function cond.player_health_below(value) health_fraction(value); return function() local r,e=player_ratio(); if r==nil then return nil,e end; return r < value end end
function cond.player_health_above(value) health_fraction(value); return function() local r,e=player_ratio(); if r==nil then return nil,e end; return r > value end end
function cond.player_health_between(low, high) health_fraction(low); health_fraction(high); if low > high then error('minimum health fraction exceeds maximum', 2) end; return function() local r,e=player_ratio(); if r==nil then return nil,e end; return r >= low and r <= high end end
function cond.storage_equals(key, expected)
  if type(key) ~= 'string' or key == '' or (type(expected) ~= 'string' and type(expected) ~= 'number' and type(expected) ~= 'boolean') then error('storage_equals requires a key and scalar', 2) end
  return function() local v,e=dluma.storage.get(key); if v == nil and e then return nil,e end; return v == expected end
end
function cond.elapsed(seconds, options)
  if not finite(seconds) or seconds < 0 then error('elapsed seconds must be finite and nonnegative', 2) end
  options=options or {}; if type(options) ~= 'table' then error('elapsed options must be a table', 2) end
  if options.restart ~= nil and type(options.restart)~='boolean' then error('elapsed restart must be boolean',2) end
  local random_add=options.random_add or 0; if not finite(random_add) or random_add < 0 or random_add > 3600 then error('elapsed random_add must be finite and in 0..3600 seconds',2) end
  local started,threshold=nil,nil; local restart=options.restart == true
  return function() local now=dluma.clock.monotonic_ms(); if not started then started=now; threshold=seconds+random_unit()*random_add; return threshold==0 end; if now-started <= threshold*1000 then return false end; if restart then started=nil; threshold=nil end; return true end
end
local function endpoint_position(value)
  local endpoint,err=value,nil
  if type(value) == 'string' then endpoint,err=dluma.world.find(value) end
  if not endpoint then return nil,err end
  local pos,problem=endpoint:position(); if not pos then return nil,problem end
  return pos
end
local function endpoint_direction(value)
  local endpoint,err=value,nil
  if type(value) == 'string' then endpoint,err=dluma.world.find(value) end
  if not endpoint then return nil,err end
  local direction,problem
  if type(endpoint.body_direction)=='function' then direction,problem=endpoint:body_direction() else direction,problem=endpoint:forward_direction() end
  if not direction then return nil,problem end
  local length=math.sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z); if not finite(length) or length<0.0001 then return error_of('invalid_forward_direction','endpoint forward direction is invalid','world.position') end
  return {x=direction.x/length,y=direction.y/length,z=direction.z/length}
end
function cond.distance(left, right, options)
  options=options or {}; local relation=options.relation or 'less'; local target=options.distance; local dimensions=options.dimensions or 3; local epsilon=options.epsilon or 0
  if not finite(target) or target < 0 or not finite(epsilon) or epsilon < 0 or epsilon > 100000 or (dimensions ~= 1 and dimensions ~= 2 and dimensions ~= 3) then error('invalid distance options', 2) end
  if relation ~= 'less' and relation ~= 'less_equal' and relation ~= 'greater' and relation ~= 'greater_equal' and relation ~= 'equal' then error('unknown distance relation', 2) end
  return function() local a,e=endpoint_position(left); if not a then return nil,e end; local b,problem=endpoint_position(right); if not b then return nil,problem end; local dx,dy,dz=b.x-a.x,b.y-a.y,b.z-a.z; local value; if dimensions==3 then value=math.sqrt(dx*dx+dy*dy+dz*dz) elseif dimensions==2 then value=math.sqrt(dx*dx+dz*dz) else local forward,forward_problem=endpoint_direction(left); if not forward then return nil,forward_problem end; value=dx*forward.x+dy*forward.y+dz*forward.z end; if relation=='less' then return value < target elseif relation=='less_equal' then return value <= target elseif relation=='greater' then return value > target elseif relation=='greater_equal' then return value >= target else return math.abs(value-target) <= epsilon end end
end
local active_mod, flow_tokens, watch_tokens = nil, {}, {}
-- Retry an author-owned ready check on the existing game-frame timer.
local readiness_generation,pending_readiness=dluma._readiness_generation,{}
local function wait_ready(context,probe,on_ready,options)
  local function invalid()
    return error_of('invalid_readiness_request','expected two callbacks and finite interval/timeout options','core.timers')
  end
  local mod=active_mod
  if type(context)~='table' or not mod then
    return error_of('invalid_readiness_context','pass the current map callback context','core.timers')
  end
  local map,project,generation=context.map,context.project,context.map_generation
  if type(map)~='string' or map=='' or type(project)~='string' or
     not finite(generation) or generation%1~=0 or generation<1 or generation>4294967295 or
     readiness_generation()~=generation or dluma.current_map()~=map or (dluma.current_project() or '')~=project then
    return error_of('invalid_readiness_context','pass the current map callback context','core.timers')
  end
  if type(probe)~='function' or type(on_ready)~='function' then return invalid() end
  if options==nil then options={} end
  if type(options)~='table' then return invalid() end
  for key in next,options do
    if key~='interval' and key~='timeout' and key~='on_error' then return invalid() end
  end
  local interval,timeout,on_error=options.interval,options.timeout,options.on_error
  if interval==nil then interval=0.1 end
  if timeout==nil then timeout=5 end
  if not finite(interval) or interval<0.05 or interval>5 or not finite(timeout)
     or timeout<=interval or timeout>120 or (on_error~=nil and type(on_error)~='function') then return invalid() end
  local deadline=dluma.clock.monotonic_ms()+timeout*1000
  -- A budget-limited unload callback can be skipped; release requests
  -- from departed scopes before they can take the new owner's quota.
  for retire in next,pending_readiness do retire(map,project,generation) end
  local state,token,unload,retire='pending',nil,nil,nil
  local function finish(result)
    if state~='pending' then return false end
    state=result
    if retire then pending_readiness[retire]=nil end
    if token then dluma.timer.cancel(token); token=nil end
    if unload then mod:off(unload); unload=nil end
    return true
  end
  retire=function(current_map,current_project,current_generation)
    if current_map~=map or current_project~=project or current_generation~=generation then finish('scope_ended') end
  end
  local function refresh_scope()
    retire(dluma.current_map(),dluma.current_project() or '',readiness_generation())
  end
  local function fail(context,result,problem)
    if finish(result) and on_error then on_error(context,problem) end
  end
  local function tick(current)
    retire(current.map,current.project,readiness_generation())
    if state~='pending' then return end
    if dluma.clock.monotonic_ms()>=deadline then
      local _,problem=error_of('readiness_timeout','the readiness deadline elapsed','core.timers')
      fail(current,'timed_out',problem); return
    end
    local ok,value,problem=pcall(probe,current)
    if not ok or (problem~=nil and type(problem)~='table') then
      local _,failure=error_of('readiness_probe_failed','the readiness probe threw or returned an invalid error','core.timers')
      fail(current,'failed',failure); return
    end
    if problem~=nil then
      if problem.retryable~=true then fail(current,'failed',problem) end
      return
    end
    if value~=nil and value~=false and finish('ready') then on_ready(current,value) end
  end
  local e
  token,e=dluma.timer.every(interval,tick)
  if not token then return nil,e end
  unload,e=mod:on_map_unload(function() finish('scope_ended') end)
  if not unload then finish('failed'); return nil,e end
  pending_readiness[retire]=true
  return {status=function() refresh_scope(); return state end,
          cancel=function() refresh_scope(); return finish('cancelled') end}
end
local flow = {}
local max_active_flows, max_pending_steps = 8, 16
local active_flow_count, pending_step_count, next_flow_id = 0, 0, 0
local script_random_seed = random_state
local function scalar(value) return type(value)=='string' or type(value)=='number' or type(value)=='boolean' end
local function flow_step(kind, fields) fields=fields or {}; fields.kind=kind; return fields end
function flow.wait(seconds) if not finite(seconds) or seconds<0 then error('wait seconds must be finite and nonnegative',2) end; return flow_step('wait',{delay=seconds,waits=true}) end
function flow.enable(names, enabled, options) if type(names)~='table' or #names==0 or type(enabled)~='boolean' then error('enable requires a nonempty name list and a boolean',2) end; for i=1,#names do if type(names[i])~='string' or names[i]=='' then error('enable names must be exact strings',2) end end; return flow_step('enable',{names=names,enabled=enabled,options=options}) end
function flow.run_chain(name) if type(name)~='string' or name=='' then error('run_chain requires an exact name',2) end; return flow_step('run_chain',{name=name}) end
function flow.subtitle(text,duration,force) if type(text)~='string' or not finite(duration) or duration<0 then error('subtitle requires text and finite duration',2) end; return flow_step('subtitle',{text=text,duration=duration,force=force==true}) end
function flow.radio_dialog(speaker,group) if type(speaker)~='string' or type(group)~='string' or speaker=='' or group=='' then error('radio_dialog requires speaker and group',2) end; return flow_step('radio_dialog',{speaker=speaker,group=group}) end
function flow.storage_set(key,value) if type(key)~='string' or key=='' or not scalar(value) then error('storage_set requires key and scalar',2) end; return flow_step('storage_set',{key=key,value=value}) end
function flow.quest_start(id) if type(id)~='string' or id=='' then error('quest_start requires an id',2) end; return flow_step('quest_start',{id=id}) end
function flow.quest_advance(id,phase) if type(id)~='string' or type(phase)~='string' or id=='' or phase=='' then error('quest_advance requires id and phase',2) end; return flow_step('quest_advance',{id=id,phase=phase}) end
function flow.call(fn) if type(fn)~='function' then error('flow.call requires a function',2) end; return flow_step('call',{fn=fn}) end
function flow.nested(sequence) if type(sequence)~='table' or type(sequence.start)~='function' or type(sequence.cancel)~='function' then error('nested requires a flow sequence',2) end; return flow_step('nested',{sequence=sequence}) end
function flow.random(steps,options) if type(steps)~='table' or #steps==0 then error('random requires nonempty steps',2) end; options=options or {}; if type(options)~='table' then error('random options must be a table',2) end; return flow_step('random',{steps=steps,no_repeat=options.no_repeat==true}) end
local function validate_step(step)
  if type(step)~='table' or type(step.kind)~='string' then return error_of('flow_step_invalid','every flow step must be a typed constructor result','lua.runtime') end
  if step.when and type(step.when)~='function' then return error_of('flow_step_when_invalid','step when must be a predicate','lua.runtime') end
  if step.delay~=nil and (not finite(step.delay) or step.delay<0) then return error_of('flow_delay_invalid','step delay must be finite and nonnegative','lua.runtime') end
  if step.waits~=nil and type(step.waits)~='boolean' then return error_of('flow_waits_invalid','step waits must be boolean','lua.runtime') end
  if step.timeout~=nil and (not finite(step.timeout) or step.timeout<0 or step.timeout>3600) then return error_of('flow_timeout_invalid','step timeout must be finite and in 0..3600 seconds','lua.runtime') end
  if step.on_error and step.on_error~='stop' and step.on_error~='continue' then return error_of('flow_error_policy_invalid','step on_error must be stop or continue','lua.runtime') end
  if step.kind=='random' then for i=1,#step.steps do local ok,e=validate_step(step.steps[i]); if not ok then return ok,e end end end
  return true
end
local sequence_methods = {}
local function flow_context(sequence) return {flow_token=sequence.token, sequence_id=sequence.sequence_id} end
local function remove_pending(sequence, token)
  for i=1,#sequence.pending do if sequence.pending[i]==token then sequence.pending[i]=sequence.pending[#sequence.pending]; sequence.pending[#sequence.pending]=nil; if pending_step_count>0 then pending_step_count=pending_step_count-1 end; return end end
end
local function flow_error(sequence, problem, step)
  local policy=(step and step.on_error) or sequence.options.on_error or 'stop'
  if policy=='continue' then return true end
  sequence:cancel(problem and problem.code or 'flow_error'); return false
end
local function advance(sequence) sequence.active_step=nil; sequence.index=sequence.index+1 end
local function call_step(sequence, step)
  if step.kind=='wait' then return true,'wait' end
  if step.kind=='enable' then return dluma.world.set_enabled_many(step.names,step.enabled,step.options) end
  if step.kind=='run_chain' then return dluma.actions.run_chain(step.name) end
  if step.kind=='subtitle' then return dluma.ui.send_subtitle(step.text,step.duration,step.force) end
  if step.kind=='radio_dialog' then return dluma.audio.play_radio_dialog(step.speaker,step.group) end
  if step.kind=='storage_set' then return dluma.storage.set(step.key,step.value) end
  if step.kind=='quest_start' then return dluma.quests.start(step.id) end
  if step.kind=='quest_advance' then return dluma.quests.advance_to_phase(step.id,step.phase) end
  if step.kind=='call' then local ok,v,e=pcall(step.fn,flow_context(sequence)); if not ok then return error_of('flow_call_failed',tostring(v),'lua.runtime') end; return v~=false,e end
  if step.kind=='nested' then local token,e=step.sequence:start(); if not token then return nil,e end; sequence.waiting_child=step.sequence; sequence.waiting_step=step; sequence.waiting_deadline=step.timeout and dluma.clock.monotonic_ms()+step.timeout*1000 or nil; return true,'nested' end
  return error_of('flow_step_invalid','unknown flow step','lua.runtime')
end
local function complete(sequence)
  if not sequence.active or #sequence.pending>0 then return end; sequence.active=false; sequence.completed=true; flow_tokens[sequence.token]=nil; if sequence.token then dluma.timer.cancel(sequence.token) end; if active_flow_count>0 then active_flow_count=active_flow_count-1 end; dluma.log('info','flow_completed'); if sequence.options.on_complete then pcall(sequence.options.on_complete,flow_context(sequence)) end
end
function sequence_methods:cancel(reason)
  if not self.active then return false end; self.active=false; self.cancelled=true; self.cancel_reason=reason or 'cancelled'; flow_tokens[self.token]=nil
  if self.waiting_child and self.waiting_child.active then self.waiting_child:cancel('parent_cancelled') end
  for i=1,#self.pending do dluma.timer.cancel(self.pending[i]); if pending_step_count>0 then pending_step_count=pending_step_count-1 end end; self.pending={}
  if self.token then dluma.timer.cancel(self.token) end; if active_flow_count>0 then active_flow_count=active_flow_count-1 end
  dluma.log('info','flow_cancelled'); if self.options.on_cancel then pcall(self.options.on_cancel,flow_context(self),self.cancel_reason) end; return true
end
function sequence_methods:start()
  if self.active then return error_of('flow_active','flow is already active','lua.runtime') end
  if not active_mod then return error_of('flow_mod_unavailable','declare dluma.mod before starting a flow','lua.runtime') end
  if active_flow_count>=max_active_flows then return error_of('flow_limit','active flow limit reached','lua.runtime') end
  self.active=true; self.completed=false; self.cancelled=false; self.index=1; self.pending={}; self.due=nil; self.due_index=0; self.waiting_child=nil; self.active_step=nil; self.finished_steps=false; self.random_last={}; next_flow_id=next_flow_id+1; self.sequence_id=next_flow_id; self.random_state=(script_random_seed+self.sequence_id*1103515245)%2147483647; if self.random_state==0 then self.random_state=1 end; active_flow_count=active_flow_count+1
  local function tick()
    if not self.active then return end
    if self.options.when then local v,e=run(self.options.when); if v==nil then flow_error(self,e); return end; if not v then return end end
    if self.waiting_child then local child=self.waiting_child; if child.active then if self.waiting_deadline and dluma.clock.monotonic_ms()>=self.waiting_deadline then child:cancel('nested_timeout'); self.waiting_child=nil; if flow_error(self,{code='nested_timeout'},self.waiting_step) then advance(self) end end; return end; self.waiting_child=nil; if child.cancelled then if flow_error(self,{code='nested_flow_cancelled'},self.waiting_step) then advance(self) end; return end; dluma.log('info','flow_step_completed'); advance(self); return end
    if self.finished_steps then complete(self); return end
    local step=self.active_step or self.options.steps[self.index]; if not step then self.finished_steps=true; complete(self); return end
    if step.kind=='random' then self.random_state=(self.random_state*1103515245+12345)%2147483648; local pick=(self.random_state%#step.steps)+1; local last=self.random_last[step]; if step.no_repeat and #step.steps>1 and pick==last then pick=(pick%#step.steps)+1 end; self.random_last[step]=pick; self.active_step=step.steps[pick]; return end
    if step.when then local v,e=run(step.when); if v==nil then if flow_error(self,e,step) then advance(self) end; return end; if not v then dluma.log('info','flow_step_skipped'); advance(self); return end end
    local delay=step.delay or 0; if step.timeout and delay>step.timeout then if flow_error(self,{code='flow_timeout'},step) then advance(self) end; return end
    if step.waits==false and delay>0 then if pending_step_count>=max_pending_steps then if flow_error(self,{code='flow_pending_limit'},step) then advance(self) end; return end; local pending,e; dluma.log('info','flow_step_started'); pending,e=dluma.timer.after(delay,function() remove_pending(self,pending); if self.active then local ok,problem=call_step(self,step); if ok==nil then flow_error(self,problem,step) else dluma.log('info','flow_step_completed') end; if self.active and self.finished_steps then complete(self) end end end); if not pending then if flow_error(self,e,step) then advance(self) end; return end; self.pending[#self.pending+1]=pending; pending_step_count=pending_step_count+1; advance(self); return end
    if delay>0 and self.due_index~=self.index then self.due_index=self.index; self.due=dluma.clock.monotonic_ms()+delay*1000; return end
    if self.due_index==self.index and dluma.clock.monotonic_ms()<self.due then return end; self.due=nil; self.due_index=0
    dluma.log('info','flow_step_started'); local ok,detail=call_step(self,step); if ok==nil then if flow_error(self,detail,step) then advance(self) end; return end; if detail=='nested' then return end; dluma.log('info','flow_step_completed'); advance(self)
  end
  local token,e=rule_every(0.05,tick); if not token then self.active=false; if active_flow_count>0 then active_flow_count=active_flow_count-1 end; return nil,e end; self.token=token; flow_tokens[token]=self; dluma.log('info','flow_started'); return token
end
function flow.sequence(options)
  if type(options)~='table' or type(options.steps)~='table' or #options.steps==0 then error('flow.sequence requires nonempty steps',2) end
  if options.when and type(options.when)~='function' then error('flow when must be a predicate',2) end; if options.on_complete and type(options.on_complete)~='function' then error('flow on_complete must be a function',2) end; if options.on_cancel and type(options.on_cancel)~='function' then error('flow on_cancel must be a function',2) end
  if options.on_error and options.on_error~='stop' and options.on_error~='continue' then error('flow on_error must be stop or continue',2) end
  for i=1,#options.steps do local ok,e=validate_step(options.steps[i]); if not ok then error(e.message,2) end end
  return {options=options,active=false,start=sequence_methods.start,cancel=sequence_methods.cancel}
end
local function track_phase(mod,context,contract)
  local function invalid()
    return error_of('invalid_phase_trace','expected a current map callback context and exact provider:handler contract','quests.phase_handlers','quest.phase.observe')
  end
  if type(context)~='table' or type(contract)~='string' or #contract>256
     or contract:find('%c') or not contract:match('^[^:]+:[^:]+$') then return invalid() end
  local map,project,generation=context.map,context.project,context.map_generation
  if type(map)~='string' or map=='' or type(project)~='string'
     or not finite(generation) or generation%1~=0 or generation<1 or generation>4294967295
     or dluma.current_map()~=map or (dluma.current_project() or '')~=project then return invalid() end
  local tokens,latest,status={},nil,'waiting'
  local listening=true
  local function stop(reason)
    local was_listening=listening
    if listening then listening,latest,status=false,nil,reason end
    local failure
    for i=#tokens,1,-1 do
      local token=tokens[i]
      if token then
        local ok,problem=mod:off(token)
        if ok or (problem and problem.code=='unknown_subscription') then tokens[i]=false
        elseif not failure then failure=problem end
      end
    end
    if failure then return nil,failure end
    return was_listening
  end
  local function same(current)
    return current.map_generation==generation and current.map==map and current.project==project
  end
  local function observe(current,phase)
    if not listening then return end
    if not same(current) then stop('scope_ended'); return end
    if phase.contract_id~=contract or phase.map_generation~=generation then return end
    latest={contract_id=phase.contract_id,quest_id=phase.quest_id,phase_id=phase.phase_id,
      provider=phase.provider,handler=phase.handler,binding_hash=phase.binding_hash,
      sequence=phase.sequence,wait=phase.wait,completion=phase.completion,
      local_peer=phase.local_peer,runtime_kind=phase.runtime_kind,
      shared_context=phase.shared_context,map_generation=phase.map_generation}
    status='observed'
  end
  local observer,problem=mod:observe_quest_phase(contract,observe)
  if not observer then return nil,problem end
  tokens[1]=observer
  local unload,e=mod:on_map_unload(function() stop('scope_ended') end)
  if not unload then stop('cancelled'); return nil,e end
  tokens[2]=unload
  local load,err=mod:on_map_load(function(current) if not same(current) then stop('scope_ended') end end)
  if not load then stop('cancelled'); return nil,err end
  tokens[3]=load
  return {
    status=function() return status end,
    latest=function()
      if not latest then return nil end
      local copied={}
      for key,value in next,latest do copied[key]=value end
      return copied
    end,
    cancel=function() return stop('cancelled') end
  }
end
local function install_mod(mod)
  active_mod=mod; local native_off=mod.off
  function mod:track_phase(ctx,contract) return track_phase(mod,ctx,contract) end
  function mod:off(token) local sequence=flow_tokens[token]; if sequence then return sequence:cancel('mod_off') end; local watch=watch_tokens[token]; if watch then watch.active=false; watch_tokens[token]=nil; dluma.log('info','watch_removed') end; return native_off(self,token) end
  function mod:watch(predicate_fn, options)
    local fn,e=predicate(predicate_fn); if not fn then return nil,e end; options=options or {}; if type(options) ~= 'table' then return error_of('invalid_watch_options', 'watch options must be a table', 'lua.runtime') end
    local interval=options.interval or 0.10; if not finite(interval) or interval < 0.05 or interval > 60 then return error_of('watch_interval_invalid', 'watch interval must be 0.05..60 seconds', 'lua.runtime') end
    local policy=options.on_error or 'pause'; if policy~='pause' and policy~='stop' and policy~='log' then return error_of('invalid_watch_error_policy','watch on_error must be pause, stop, or log','lua.runtime') end
    for _,name in ipairs({'on_enter','on_leave','on_change'}) do if options[name] ~= nil and type(options[name]) ~= 'function' then return error_of('watch_callback_invalid',name .. ' must be a function','lua.runtime') end end
    local watch={active=true,previous=false,initialized=false,paused=false,last_error_ms=0}; local token
    local function fail(problem) if policy == 'stop' then dluma.log('warn','watch_error: ' .. tostring(problem and problem.code or problem)); watch.active=false; watch_tokens[token]=nil; if token then dluma.timer.cancel(token) end elseif policy == 'log' then local now=dluma.clock.monotonic_ms(); if now-watch.last_error_ms>=1000 then watch.last_error_ms=now; dluma.log('warn', 'watch_error: ' .. tostring(problem and problem.code or problem)) end else dluma.log('warn','watch_error: ' .. tostring(problem and problem.code or problem)); watch.paused=true end end
    token,e=rule_every(interval, function() if not watch.active or watch.paused then return end; local current,problem=run(fn); if current == nil then fail(problem); return end; if not watch.initialized then watch.initialized,watch.previous=true,current; dluma.log('info','watch_baseline'); if current and options.immediate == true and options.on_enter then dluma.log('info','watch_enter'); options.on_enter({watch_token=token}) end; return end; if current ~= watch.previous then local before=watch.previous; watch.previous=current; if options.on_change then options.on_change({watch_token=token}, current, before) end; if not watch.active then return end; if current and options.on_enter then dluma.log('info','watch_enter'); options.on_enter({watch_token=token}) elseif not current and options.on_leave then dluma.log('info','watch_leave'); options.on_leave({watch_token=token}) end end end)
    if token then watch.token=token; watch_tokens[token]=watch; dluma.log('info','watch_registered') end; return token,e
  end
end
local std={ once=function(fn) local fired=false; return function(...) if fired then return nil end; fired=true; return fn(...) end end, cooldown=function(seconds,fn) if not finite(seconds) or seconds<0 or type(fn)~='function' then error('invalid cooldown',2) end; local ready=true; return function(...) if not ready then return false end; ready=false; local result=fn(...); dluma.timer.after(seconds,function() ready=true end); return result end end, all=cond.all, any=cond.any, not_=cond.not_, player_health_below=cond.player_health_below, inside_sensor=cond.inside_sensor, object_enabled=cond.object_enabled, require_object=function(name,class_name) return function() return dluma.world.find(name,class_name) end end }
-- One bounded scalar in the caller's existing host storage namespace.
do
  local bank_key, header, max_slots = 'dlw.progress.slots', 'DLP1\n', 8
  local function progress_error(code, message, slot, retryable)
    return error_of(code, message, 'storage.mod', 'storage.mod', slot, retryable)
  end
  local function valid_slot(id)
    return type(id)=='string' and #id<=32 and id:match('^[a-z0-9][a-z0-9_-]*$')~=nil
  end
  local function bad_slot()
    return progress_error('invalid_progress_slot', 'slot must be 1..32 lowercase letters, digits, _ or - and start with a letter or digit')
  end
  local function valid_text(text, limit)
    return type(text)=='string' and #text<=limit and not text:find('\0',1,true) and utf8.len(text)~=nil
  end
  local function valid_record(version, checkpoint, data)
    return finite(version) and version>=1 and version<=2147483647 and version%1==0
      and valid_text(checkpoint,64) and checkpoint~='' and not checkpoint:find('%c')
      and valid_text(data,1024)
  end
  local function corrupt()
    return progress_error('progress_corrupt','stored progress is malformed; no slot was changed')
  end
  local function read_bank()
    local scope=dluma.script_scope()
    if scope~='project' and scope~='map' then
      return progress_error('progress_scope_not_supported','progress slots require project or map scope')
    end
    local project=dluma.current_project()
    if type(project)~='string' or project=='' then
      return progress_error('progress_project_unavailable','wait for the Workshop project context',nil,true)
    end
    local raw,e=dluma.storage.get(bank_key)
    if e then return nil,e end
    if raw==nil then return {},{} end
    if type(raw)~='string' or #raw>10000 then return corrupt() end
    if raw:sub(1,#header)~=header then
      if raw:match('^DLP[0-9]+\n') then
        return progress_error('progress_format_unsupported','stored progress uses a different format; no slot was changed')
      end
      return corrupt()
    end
    local count=raw:byte(#header+1)
    if not count or count<48 or count>48+max_slots or raw:sub(#header+2,#header+2)~='\n' then return corrupt() end
    local bank, names, pos = {}, {}, #header+3
    for i=1,count-48 do
      local first,last,id,v,c,d=raw:find('^([a-z0-9_-]+):([0-9]+):([0-9]+):([0-9]+):',pos)
      if not first or not valid_slot(id) or bank[id] or #v>10 or #c>2 or #d>4 then return corrupt() end
      local version, checkpoint_size, data_size=tonumber(v),tonumber(c),tonumber(d)
      local next_record=last+checkpoint_size+data_size+1
      if next_record>#raw+1 then return corrupt() end
      local checkpoint=raw:sub(last+1,last+checkpoint_size)
      local data=raw:sub(last+checkpoint_size+1,next_record-1)
      if not valid_record(version,checkpoint,data) then return corrupt() end
      bank[id]={version=version,checkpoint=checkpoint,data=data}
      names[i],pos=id,next_record
    end
    if pos~=#raw+1 then return corrupt() end
    return bank,names
  end
  local function write_bank(bank, names, slot)
    table.sort(names)
    local chunks={header,tostring(#names),'\n'}
    for i=1,#names do
      local id=names[i]
      local record=bank[id]
      chunks[#chunks+1]=string.format('%s:%d:%d:%d:',id,record.version,#record.checkpoint,#record.data)
      chunks[#chunks+1]=record.checkpoint
      chunks[#chunks+1]=record.data
    end
    local ok,e=dluma.storage.set(bank_key,table.concat(chunks))
    if e then return nil,e end
    if not ok then return progress_error('progress_write_failed','storage did not accept the updated slots',slot) end
    return true
  end
  function std.progress_list()
    local bank,names=read_bank(); if not bank then return nil,names end
    table.sort(names)
    return names
  end
  function std.progress_summaries()
    local bank,names=read_bank(); if not bank then return nil,names end
    table.sort(names)
    local rows={}
    for i,id in ipairs(names) do
      local record=bank[id]
      rows[i]={id=id,version=record.version,checkpoint=record.checkpoint}
    end
    return rows
  end
  function std.progress_load(id)
    if not valid_slot(id) then return bad_slot() end
    local bank,e=read_bank(); if not bank then return nil,e end
    return bank[id]
  end
  function std.progress_save(id, record)
    if not valid_slot(id) then return bad_slot() end
    local function invalid()
      return progress_error('invalid_progress_record','expected version, checkpoint and optional UTF-8 data (max 1024 bytes)',id)
    end
    if type(record)~='table' then return invalid() end
    for key in next,record do
      if key~='version' and key~='checkpoint' and key~='data' then return invalid() end
    end
    local version,checkpoint,data=record.version,record.checkpoint,record.data
    if data==nil then data='' end
    if not valid_record(version,checkpoint,data) then return invalid() end
    local bank,names=read_bank(); if not bank then return nil,names end
    if not bank[id] then
      if #names>=max_slots then return progress_error('progress_slot_limit','reset a named slot before adding another',id) end
      names[#names+1]=id
    end
    bank[id]={version=version,checkpoint=checkpoint,data=data}
    return write_bank(bank,names,id)
  end
  local function remove_slot(bank,names,id)
    bank[id]=nil
    for i=1,#names do if names[i]==id then table.remove(names,i); break end end
    return write_bank(bank,names,id)
  end
  function std.progress_reset(id)
    if not valid_slot(id) then return bad_slot() end
    local bank,names=read_bank(); if not bank then return nil,names end
    if not bank[id] then return true end
    return remove_slot(bank,names,id)
  end
  -- Check the complete record shown for confirmation and update the same bank read.
  function std.progress_reset_if_unchanged(id,expected)
    if not valid_slot(id) then return bad_slot() end
    local function invalid()
      return progress_error('invalid_progress_record','expected the full record returned by progress_load',id)
    end
    if type(expected)~='table' then return invalid() end
    local version,checkpoint,data
    for key,value in next,expected do
      if key=='version' then version=value
      elseif key=='checkpoint' then checkpoint=value
      elseif key=='data' then data=value
      else return invalid() end
    end
    if not valid_record(version,checkpoint,data) then return invalid() end
    local bank,names=read_bank(); if not bank then return nil,names end
    local current=bank[id]
    if not current or current.version~=version or current.checkpoint~=checkpoint or current.data~=data then
      return progress_error('progress_slot_changed','the save changed after it was shown; refresh and ask again',id)
    end
    return remove_slot(bank,names,id)
  end
end
std.rule=function(mod,specification) if type(mod)~='table' or type(specification)~='table' then error('rule expects mod and specification',2) end; return mod:watch(specification.when or specification.predicate, specification) end
local xui, hud = {}, dluma.hud
xui.timeline=hud.timeline_snapshot
local function path_error(path) return error_of('invalid_argument', 'Expected a bounded XUI screen and ancestry path', 'hud.visibility', 'ui.overlay', tostring(path)) end
-- A copied preference binding over the existing owner-scoped read and event.
function std.bind_options(keys,on_change,on_error)
  local function invalid()
    return error_of('invalid_config_binding','expected 1..16 distinct config keys and callback functions','configuration.mod','configuration.read')
  end
  if dluma.script_scope()~='global' then
    return error_of('config_live_scope_unsupported','this preview delivers live configuration events to global Lua mods','configuration.mod','configuration.read')
  end
  local mod=active_mod
  if not mod then
    return error_of('config_binding_mod_unavailable','declare dluma.mod before binding options','configuration.mod','configuration.read')
  end
  if type(keys)~='table' or type(on_change)~='function'
    or (on_error~=nil and type(on_error)~='function') then return invalid() end
  local count=#keys
  if count<1 or count>16 then return invalid() end
  local order,wanted,n={},{},0
  for index,key in next,keys do
    if type(index)~='number' or index%1~=0 or index<1 or index>count or
       type(key)~='string' or #key<1 or #key>64 or not key:match('^[A-Za-z0-9_.-]+$')
       or key:sub(-1)=='.' or wanted[key] then return invalid() end
    order[index],wanted[key],n=key,true,n+1
  end
  if n~=count then return invalid() end
  local values={}
  local function read(key)
    local value,problem=dluma.configuration.get(key)
    if problem then return nil,problem end
    if value==nil then return error_of('config_read_failed','the current option value could not be read','configuration.mod','configuration.read',key) end
    return value
  end
  for i=1,count do
    local key=order[i]
    local value,problem=read(key)
    if problem then return nil,problem end
    values[key]=value
  end
  local function snapshot()
    local copy={}
    for i=1,count do local key=order[i]; copy[key]=values[key] end
    return copy
  end
  local token,problem=mod:on_config_changed(function(ctx,change)
    local key=change.key
    if not wanted[key] then return end
    -- The queued event can predate this binding's initial or latest read.
    local value,read_error=read(key)
    if read_error then
      if on_error then on_error(ctx,read_error) end
      return
    end
    local old=values[key]
    if value==old then return end
    values[key]=value
    on_change(ctx,snapshot(),{key=key,old_value=old,value=value})
  end)
  if not token then return nil,problem end
  return {
    snapshot=snapshot,
    cancel=function()
      if not token then return false end
      local ok,err=mod:off(token)
      if ok then token=nil end
      return ok,err
    end
  }
end
local function segment(value)
  return type(value)=='string' and value~='' and value~='.' and value~='..' and not value:find('[%c/:\\]')
end
-- Horizontal coordinate conversions from existing owner-bound world readers.
do
  local function anchor_error(code,message,name,retryable)
    return error_of(code,message,'world.position','world.query',name,retryable)
  end
  local function bounded(value,limit)
    return finite(value) and math.abs(value)<=limit
  end
  local function world_point(value)
    return type(value)=='table' and bounded(value.x,1000000)
      and bounded(value.y,1000000) and bounded(value.z,1000000)
  end
  local function valid_name(value)
    return type(value)=='string' and #value>=1 and #value<=95 and not value:find('%c')
  end
  local function invalid_anchor()
    return anchor_error('invalid_anchor','expected an exact world object name or a handle from world.find')
  end
  local function stale_anchor(name)
    return anchor_error('stale_object_handle','the anchor changed during the frame read; resolve it again',name,true)
  end
  local function capture_anchor(object)
    if type(object.position)~='function' or type(object.forward_direction)~='function'
      or type(object.is_valid)~='function' then return invalid_anchor() end
    local generation=object.map_generation
    if not finite(generation) or generation<1 then return stale_anchor(object.name) end
    local point,e=object:position()
    if e then return nil,e end
    if not world_point(point) then
      return anchor_error('invalid_anchor_point','the anchor did not return a finite world position',object.name,true)
    end
    local id,name,class_name=object.id,object.name,object.class_name
    if object.map_generation~=generation then return stale_anchor(name) end
    local direction,problem=object:forward_direction()
    if problem then return nil,problem end
    if not object:is_valid() or object.map_generation~=generation
      or object.id~=id or object.name~=name or object.class_name~=class_name then return stale_anchor(name) end
    local dx,dz
    if world_point(direction) then dx,dz=direction.x,direction.z end
    local horizontal_sq=dx and (dx*dx+dz*dz)
    if not horizontal_sq or horizontal_sq<0.00000001 then
      return anchor_error('anchor_horizontal_forward_unavailable','the anchor has no usable horizontal direction',name)
    end
    local length=math.sqrt(horizontal_sq)
    local x,y,z,fx,fz=point.x,point.y,point.z,dx/length,dz/length
    local lx,lz=fz,-fx
    local frame={name=name,id=id,class_name=class_name,map_generation=generation,
      origin={x=x,y=y,z=z},forward={x=fx,y=0,z=fz},lateral={x=lx,y=0,z=lz}}
    function frame:to_local(value)
      if not world_point(value) then
        return anchor_error('invalid_anchor_point','expected a finite XYZ point within world coordinate bounds',name)
      end
      local ax,az=value.x-x,value.z-z
      return {forward=ax*fx+az*fz,lateral=ax*lx+az*lz,up=value.y-y}
    end
    function frame:to_world(value)
      if type(value)~='table' or not bounded(value.forward,3000000)
        or not bounded(value.lateral,3000000) or not bounded(value.up,3000000) then
        return anchor_error('invalid_anchor_offset','expected finite forward, lateral and up offsets',name)
      end
      local target={x=x+fx*value.forward+lx*value.lateral,y=y+value.up,
        z=z+fz*value.forward+lz*value.lateral}
      if not world_point(target) then
        return anchor_error('anchor_coordinate_out_of_range','the converted point exceeds world coordinate bounds',name)
      end
      return target
    end
    return frame
  end
  function std.anchor_frame(anchor,expected_class)
    if type(anchor)=='string' then
      if not valid_name(anchor) or (expected_class~=nil and not valid_name(expected_class)) then return invalid_anchor() end
      local object,e=dluma.world.find(anchor,expected_class)
      if not object then return nil,e end
      anchor=object
    elseif type(anchor)~='userdata' or expected_class~=nil then return invalid_anchor() end
    local ok,frame,e=pcall(capture_anchor,anchor)
    if not ok then return invalid_anchor() end
    return frame,e
  end
end
function xui.element(screen, path)
  screen=screen or 'HUD.xui'
  if not segment(screen) or #screen>127 or type(path)~='string' or #path>383 or path=='' or path:sub(-1)=='/' or path:find('//',1,true) then return path_error(path) end
  for name in path:gmatch('[^/]+') do if not segment(name) then return path_error(path) end end
  local selector={}
  function selector:child(name) if not segment(name) then return path_error(name) end; return xui.element(screen,(path=='screen' and '' or path)..'/'..name) end
  function selector:children(offset) return hud.list_children(path, screen, offset) end
  function selector:get(property)
    if not segment(property) then return path_error(property) end
    if property=='position' or property=='color' then return hud.get_vector_property(path,property,screen) end
    if property=='text' then return hud.get_text(path,screen) end
    return hud.get_property(path,property,screen)
  end
  function selector:set(property, value)
    if property=='visible' and type(value)=='boolean' then return (value and hud.show or hud.hide)(path,screen) end
    if property=='position' and type(value)=='table' and finite(value.x) and finite(value.y) and finite(value.z) then return hud.set_position(path,value.x,value.y,value.z,screen) end
    if property=='color' and type(value)=='table' and finite(value.r) and finite(value.g) and finite(value.b) and finite(value.a) then return hud.set_color(path,value.r,value.g,value.b,value.a,screen) end
    if property=='opacity' and finite(value) then return hud.set_opacity(path,value,screen) end
    if property=='animation_speed' and finite(value) then return hud.set_animation_speed(path,value,screen) end
    if property=='text_key' and segment(value) then return hud.set_text_key(path,value,screen) end
    return error_of('invalid_argument','Unknown writable property or incorrect value type','hud.visibility','ui.overlay',path)
  end
  function selector:play_animation(name)
    if type(name)~='string' or name=='' then return path_error(name) end
    return hud.start_animation(path,name,screen)
  end
  function selector:stop_animation() return hud.stop_animation(path,screen) end
  function selector:reset_visibility() return hud.reset(path,screen) end
  return selector
end
local xui_inspect_properties={
  visible=true, opacity=true, position=true, color=true, text=true,
  animation_playing=true, animation_time=true, animation_speed=true
}
function xui.inspect(screen, path, properties)
  if (screen~=nil and type(screen)~='string') or type(path)~='string' or path:sub(1,1)~='/' then
    return error_of('invalid_argument','expected an exact rooted XUI path such as /Parent/Child','hud.visibility','ui.overlay')
  end
  local selector,e=xui.element(screen,path)
  if not selector then return nil,e end
  local function bad_properties()
    return error_of('invalid_argument','expected a dense list of 1..8 distinct supported XUI properties','hud.visibility','ui.overlay',path)
  end
  if type(properties)~='table' then return bad_properties() end
  local count=#properties
  if count<1 or count>8 then return bad_properties() end
  local ordered,seen,entries={},{},0
  for index,name in next,properties do
    if type(index)~='number' or index%1~=0 or index<1 or index>count or
       type(name)~='string' or not xui_inspect_properties[name] or seen[name] then return bad_properties() end
    ordered[index],seen[name],entries=name,true,entries+1
  end
  if entries~=count then return bad_properties() end
  -- The existing readers independently resolve the exact rooted path. No
  -- borrowed element, document token or atomicity is inferred across reads.
  local values={}
  for i=1,count do
    local name=ordered[i]
    local value,problem=selector:get(name)
    if problem then return nil,problem end
    if value==nil then
      return error_of('xui_property_read_failed','the live XUI property could not be read','hud.visibility','ui.overlay',path)
    end
    values[name]=value
  end
  return values
end
function xui.replace_document(screen, original, replacement)
  if type(screen)~='string' then return path_error(screen) end
  local name=screen:lower()
  if name~='hud' and name~='hud.xui' then return error_of('unsupported_capability','No document replacement backend for this screen','hud.document','ui.overlay',screen) end
  return hud.swap_document(original,replacement)
end
-- Round up fractional milliseconds without losing an exact interval to
-- double rounding in the game timer's seconds-to-milliseconds conversion.
local function game_delay_at_least(seconds)
  local ms=math.floor(seconds*1000)
  if ms/1000<seconds then ms=ms+1 end
  return ms==86400000 and 86400 or (ms+0.25)/1000
end

-- Admit a leading edge immediately; the timer only reopens the gate.
function std.cooldown_game(seconds,callback)
  local function failure(code,message)
    return error_of(code,message,'core.timers','game.read')
  end
  if not finite(seconds) or seconds<0.01 or seconds>86400 or type(callback)~='function' then
    return failure('invalid_cooldown','expected 0.01..86400 seconds and a callback')
  end
  local scope=dluma.script_scope()
  if scope~='project' and scope~='map' then
    return failure('scope_denied','cooldown_game requires project or map Lua')
  end
  local map_api,timer=dluma.map,dluma.timer
  if not (map_api and type(map_api.current)=='function' and type(map_api.is_current)=='function'
      and timer and type(timer.after_game)=='function' and type(readiness_generation)=='function') then
    return failure('unsupported_capability','cooldown_game requires map identity and pause-aware timers')
  end
  local snapshot,issue=map_api.current()
  if not snapshot then return nil,issue end
  local _,lifetime=readiness_generation()
  if not lifetime then
    return failure('unsupported_capability','cooldown_game requires a map timer lifetime')
  end
  local delay=game_delay_at_least(seconds)
  local cooling=false
  return {trigger=function(_,...)
    local _,active_lifetime=readiness_generation()
    local current,problem=map_api.is_current(snapshot)
    if problem then return nil,problem end
    if not current or active_lifetime~=lifetime then
      return failure('stale_map_generation','this cooldown belongs to an earlier map load; create a new handle')
    end
    if cooling then return false end
    -- Reserve a single timer before author code. Permission, quota failure,
    -- and synchronous reentrant calls must not run a second effect.
    local token,err=timer.after_game(delay,function() cooling=false end)
    if not token then return nil,err end
    cooling=true
    local ok,result,callback_issue=pcall(callback,...)
    if ok and not ((result==nil or result==false) and callback_issue~=nil) then return true end
    if ok and type(callback_issue)=='table' and type(callback_issue.code)=='string' then
      return nil,callback_issue
    end
    local message=not ok and type(result)=='string' and result:sub(1,512) or 'cooldown callback failed'
    return failure('cooldown_callback_failed',message)
  end}
end

local function vitals_watch_failure(code,message)
  return error_of(code,message,'player.vitals','player.read')
end

local function vitals_watch_callback(callback,code,default_message,...)
  local ok,value,problem=pcall(callback,...)
  if ok then
    if not ((value==nil or value==false) and problem~=nil) then return end
    if type(problem)=='table' and type(problem.code)=='string' then return problem end
  end
  local message=not ok and type(value)=='string' and value:sub(1,512) or default_message
  local _,issue=vitals_watch_failure(code,message)
  return issue
end

local function watch_player_vitals_samples(name,interval,reset,consume,on_error,allow_rebaseline)
  local scope=dluma.script_scope()
  if scope~='map' and scope~='project' then
    return vitals_watch_failure('scope_denied',name..' requires project or map Lua')
  end
  local map_api,player_api,timer=dluma.map,dluma.player,dluma.timer
  if not (map_api and type(map_api.current)=='function' and type(map_api.is_current)=='function'
      and player_api and type(player_api.vitals)=='function' and timer
      and type(timer.every_game)=='function' and type(timer.cancel)=='function'
      and type(readiness_generation)=='function') then
    return vitals_watch_failure('unsupported_capability',name..' requires map identity, vitals and pause-aware timers')
  end
  local map,issue=map_api.current()
  if not map then return nil,issue end
  local generation,lifetime=readiness_generation()
  if generation~=map.map_generation or not lifetime then
    return vitals_watch_failure('unsupported_capability',name..' requires a current map timer lifetime')
  end
  local function current()
    local active_generation,active_lifetime=readiness_generation()
    return active_generation==generation and active_lifetime==lifetime and map_api.is_current(map)==true
  end
  local token
  local function cancel()
    if not token then return false end
    local pending=token
    token=nil
    reset()
    return timer.cancel(pending)
  end
  local function fail(problem)
    cancel()
    if on_error and pcall(on_error,problem) then return end
    local code=type(problem.code)=='string' and problem.code:sub(1,80):gsub('%c',' ') or 'player_vitals_watch_failed'
    dluma.log('warn',name..': '..code..(on_error and ' (error reporter failed)' or ''))
  end
  token,issue=timer.every_game(game_delay_at_least(interval),function()
    if not token then return end
    if not current() then cancel(); return end
    local sample,problem=player_api.vitals()
    if not current() then cancel(); return end
    if sample==nil then
      reset() -- First valid sample after a gap can be a new spawn.
      if type(problem)=='table' and not problem.retryable then fail(problem) end
      return
    end
    if type(sample)~='table' or type(sample.alive)~='boolean' then
      local _,err=vitals_watch_failure('invalid_host_result','the player vitals sample has no valid alive state')
      fail(err)
      return
    end
    if sample.map_generation~=map.map_generation then reset(); return end
    problem=consume(sample)
    if problem then fail(problem) end
  end)
  if not token then return nil,issue end
  local handle={cancel=cancel}
  if allow_rebaseline then
    handle.rebaseline=function()
      if not token then return false end
      if not current() then cancel(); return false end
      reset()
      return true
    end
  end
  return handle
end

-- Report edges only across consecutive confirmed stock alive samples.
function std.watch_player_alive(options)
  local function invalid()
    return vitals_watch_failure('invalid_player_alive_watch','expected an on_change callback, optional on_error and a 0.1..5 second interval')
  end
  if type(options)~='table' then return invalid() end
  for key in next,options do
    if key~='interval' and key~='on_change' and key~='on_error' then return invalid() end
  end
  local interval,on_change,on_error=options.interval,options.on_change,options.on_error
  if interval==nil then interval=0.2 end
  if not finite(interval) or interval<0.1 or interval>5 or type(on_change)~='function'
     or (on_error~=nil and type(on_error)~='function') then return invalid() end
  local previous
  local function consume(sample)
    local before=previous
    previous=sample.alive
    if before==nil or previous==before then return end
    return vitals_watch_callback(on_change,'player_alive_callback_failed','player alive callback failed',sample,before)
  end
  return watch_player_vitals_samples('watch_player_alive',interval,function() previous=nil end,consume,on_error)
end

-- Observe a net decline, not a native hit, damage source or death event.
function std.watch_player_health_loss(options)
  local function invalid()
    return vitals_watch_failure('invalid_player_health_loss_watch',
      'expected an on_loss callback, optional on_error, a 0.1..5 second interval and a nonnegative threshold')
  end
  if type(options)~='table' then return invalid() end
  for key in next,options do
    if key~='interval' and key~='threshold' and key~='on_loss' and key~='on_error' then return invalid() end
  end
  local interval,threshold,on_loss,on_error=options.interval,options.threshold,options.on_loss,options.on_error
  if interval==nil then interval=0.2 end
  if threshold==nil then threshold=0 end
  if not finite(interval) or interval<0.1 or interval>5 or not finite(threshold) or threshold<0
     or type(on_loss)~='function' or (on_error~=nil and type(on_error)~='function') then return invalid() end
  local previous
  local function consume(sample)
    if not finite(sample.health) or sample.health<0 or not finite(sample.max_health) or sample.max_health<=0 then
      local _,err=vitals_watch_failure('invalid_host_result','the player vitals sample has invalid health')
      return err
    end
    local before=previous
    previous=sample.alive and sample or nil
    if not previous or not before or before.max_health~=sample.max_health then return end
    local amount=before.health-sample.health
    if amount<=0 or amount<threshold then return end
    -- Own the next baseline; author mutations to the delivered copies are local.
    local after={health=sample.health,max_health=sample.max_health,alive=true,map_generation=sample.map_generation}
    return vitals_watch_callback(on_loss,'player_health_loss_callback_failed','player health-loss callback failed',before,after,amount)
  end
  return watch_player_vitals_samples('watch_player_health_loss',interval,function() previous=nil end,consume,on_error,true)
end

-- One queued callback per burst, bound to the current map and its game clock.
function std.debounce_game(seconds,callback,on_error)
  local function failure(code,message)
    return error_of(code,message,'core.timers','game.read')
  end
  if not finite(seconds) or seconds<0.01 or seconds>86400 or type(callback)~='function'
     or (on_error~=nil and type(on_error)~='function') then
    return failure('invalid_debounce','expected 0.01..86400 seconds, a callback and optional error callback')
  end
  local scope=dluma.script_scope()
  if scope~='project' and scope~='map' then
    return failure('scope_denied','debounce_game requires project or map Lua')
  end
  local map_api,timer=dluma.map,dluma.timer
  if not (map_api and type(map_api.current)=='function' and type(map_api.is_current)=='function'
      and timer and type(timer.after_game)=='function' and type(timer.cancel)=='function') then
    return failure('unsupported_capability','debounce_game requires map identity and pause-aware timers')
  end
  local snapshot,issue=map_api.current()
  if not snapshot then return nil,issue end
  local delay=game_delay_at_least(seconds)
  local token,retired
  local function cancel()
    if not token then return false end
    local pending=token
    token=nil
    if timer.cancel(pending) then return true end
    -- A private pending token can only disappear through timer retirement.
    retired=true
    return false
  end
  local function stale()
    retired=true
    return failure('stale_map_generation','this debounce belongs to an earlier map load; create a new handle')
  end
  local function report(ok,result,problem)
    if ok and not ((result==nil or result==false) and problem~=nil) then return end
    if not ok or type(problem)~='table' or type(problem.code)~='string' then
      local message=not ok and type(result)=='string' and result:sub(1,512) or 'debounce callback failed'
      local _,callback_error=failure('debounce_callback_failed',message)
      problem=callback_error
    end
    if on_error and pcall(on_error,problem) then return end
    local code=problem.code:sub(1,80):gsub('%c',' ')
    dluma.log('warn','debounce_game: '..code..(on_error and ' (error reporter failed)' or ''))
  end
  local function trigger(_,...)
    if select('#',...)>16 then
      return failure('invalid_debounce_arguments','debounce_game accepts up to 16 callback arguments')
    end
    if retired then return stale() end
    local current,current_issue=map_api.is_current(snapshot)
    if not current then
      cancel()
      if current_issue then return nil,current_issue end
      return stale()
    end
    if token and not cancel() then return stale() end
    -- The timer owns these references. Cancel and unload unref the callback,
    -- so even a retained Lua handle does not retain old arguments.
    local args=table.pack(...)
    local scheduled,problem
    scheduled,problem=timer.after_game(delay,function()
      if token~=scheduled then return end
      token=nil
      timer.cancel(scheduled) -- free the one-shot slot before reentrant author code
      if not map_api.is_current(snapshot) then retired=true; return end
      report(pcall(callback,table.unpack(args,1,args.n)))
    end)
    if not scheduled then return nil,problem end
    token=scheduled
    return true
  end
  return {trigger=trigger,cancel=cancel}
end

-- Keep this seed separate from flow/rule random streams.
local periodic_seed=script_random_seed
function std.periodic_choice(options)
  local function invalid()
    return error_of('invalid_periodic_choice','expected finite interval bounds and 1..16 local callbacks','core.timers','game.read')
  end
  if type(options)~='table' then return invalid() end
  for key in next,options do
    if key~='min_seconds' and key~='max_seconds' and key~='choices' and key~='on_error' then return invalid() end
  end
  local low,high,choices,on_error=options.min_seconds,options.max_seconds,options.choices,options.on_error
  if not finite(low) or not finite(high) or low<0.01 or high>86400 or high<low
     or type(choices)~='table' or (on_error~=nil and type(on_error)~='function') then return invalid() end
  -- Work at the underlying timer's whole-millisecond precision. Compare
  -- back as seconds so values such as 1.001 are not lost to roundoff.
  local first,last=math.floor(low*1000),math.ceil(high*1000)
  if first/1000<low then first=first+1 end
  if last/1000>high then last=last-1 end
  if first>last then return invalid() end
  local callbacks,count,highest={},0,0
  for i,callback in next,choices do
    if math.type(i)~='integer' or i<1 or i>16 or type(callback)~='function' then return invalid() end
    callbacks[i]=callback
    count,highest=count+1,math.max(highest,i)
  end
  if count==0 or count~=highest then return invalid() end
  local scope=dluma.script_scope()
  if scope~='project' and scope~='map' then
    return error_of('scope_denied','periodic choice requires project or map Lua','core.timers','game.read')
  end
  if type(dluma.timer.after_game)~='function' then
    return error_of('unsupported_capability','periodic choice needs pause-aware map timers','core.timers','game.read')
  end

  periodic_seed=(periodic_seed*1103515245+12345)%2147483648
  local random=periodic_seed
  local function pick(lo,hi)
    if lo==hi then return lo end
    random=(random*1103515245+12345)%2147483648
    return lo+math.floor(random/2147483648*(hi-lo+1))
  end
  local token,active,running=nil,true,false
  local function cancel()
    if not active then return false end
    active=false
    local old=token
    token=nil
    if old then return dluma.timer.cancel(old) end
    return running
  end
  local function report(ctx,problem,index)
    active=false
    if on_error and pcall(on_error,ctx,problem,index) then return end
    local code=type(problem.code)=='string' and problem.code:sub(1,80):gsub('%c',' ') or 'periodic_choice_failed'
    local detail=type(problem.message)=='string' and problem.message:sub(1,240):gsub('%c',' ') or ''
    dluma.log('warn','periodic_choice: '..code..(on_error and ' (error reporter failed)' or '')
      ..(detail~='' and ': '..detail or ''))
  end
  local tick
  local function schedule()
    local delay=pick(first,last)
    -- after_game truncates seconds to integer milliseconds. A small
    -- offset within the selected tick avoids a floating-point underflow.
    return dluma.timer.after_game(delay==86400000 and 86400 or (delay+0.25)/1000,tick)
  end
  tick=function(ctx)
    if not active or not token then return end
    -- Free this one-shot's slot before author code and before rearming.
    -- The native timer runner retires by stable ID, not array slot.
    dluma.timer.cancel(token)
    token=nil
    local index=pick(1,count)
    running=true
    local ok,result,problem=pcall(callbacks[index],ctx,index)
    running=false
    if not active then return end
    if not ok or ((result==nil or result==false) and problem~=nil) then
      if not ok or type(problem)~='table' or type(problem.code)~='string' then
        local message=not ok and type(result)=='string' and result:sub(1,512) or 'periodic choice callback failed'
        local _,failure=error_of('periodic_choice_failed',message,'core.timers','game.read')
        problem=failure
      end
      report(ctx,problem,index)
      return
    end
    token,problem=schedule()
    if not token then report(ctx,problem,nil) end
  end
  local problem
  token,problem=schedule()
  if not token then return nil,problem end
  return {cancel=cancel}
end
std.wait_ready=wait_ready
xui.document_status=hud.document_status; xui.restore_document=hud.restore_document; xui.cancel_document=hud.cancel_document
xui.get_registered_document=hud.get_registered_document
xui.document_source=hud.document_source
-- Compose the qualified reads only. No allocating legacy object handles.
local function nearest_marker_name(value)
  return type(value)=='string' and #value>=1 and #value<=95
    and not value:find('%c') and utf8.len(value)~=nil
end
local function nearest_marker_point(value)
  return type(value)=='table' and finite(value.x) and finite(value.y) and finite(value.z)
    and math.abs(value.x)<=1000000 and math.abs(value.y)<=1000000 and math.abs(value.z)<=1000000
end
local function nearest_marker_stale(name)
  return error_of('stale_map_generation','map changed during nearest marker sampling','world.position','world.query',name,true)
end
function std.nearest_named_marker(names, expected_class)
  local function invalid()
    return error_of('invalid_argument','expected 1..16 unique exact marker names in a dense list and an optional class','world.position','world.query')
  end
  if type(names)~='table' or (expected_class~=nil and not nearest_marker_name(expected_class)) then return invalid() end
  local ordered, seen, count, last = {}, {}, 0, 0
  for i,name in pairs(names) do
    if math.type(i)~='integer' or i<1 or i>16 or ordered[i]
      or not nearest_marker_name(name) or seen[name] then return invalid() end
    ordered[i], seen[name] = name, true
    count, last = count+1, math.max(last,i)
  end
  if count==0 or count~=last then return invalid() end

  local map_api, player_api, world_api = dluma.map, dluma.player, dluma.world
  if not (map_api and type(map_api.current)=='function' and type(map_api.is_current)=='function'
      and player_api and type(player_api.position)=='function'
      and world_api and type(world_api.marker_position)=='function') then
    return error_of('unsupported_capability','nearest marker needs integrated map lifecycle, player position and named marker reads','world.position','world.query')
  end
  local snapshot=map_api.current()
  if not snapshot or math.type(snapshot.map_generation)~='integer' or snapshot.map_generation<=0 then
    return error_of('not_ready','nearest marker needs an active map','world.position','world.query',nil,true)
  end
  local generation=snapshot.map_generation
  local origin, problem=player_api.position()
  if not map_api.is_current(generation) then return nearest_marker_stale() end
  if not origin then
    if type(problem)=='table' then return nil,problem end
    return error_of('local_player_unavailable','could not read current player position','player.position','player.read',nil,true)
  end
  if not nearest_marker_point(origin) then
    return error_of('invalid_position','invalid copied local player position','player.position','player.read')
  end
  if origin.map_generation~=nil and origin.map_generation~=generation then return nearest_marker_stale() end
  local x,y,z=origin.x,origin.y,origin.z
  local best_name,best_pos,best_squared
  for i=1,count do
    local name=ordered[i]
    local position, marker_problem=world_api.marker_position(name, expected_class)
    if not map_api.is_current(generation) then return nearest_marker_stale(name) end
    if position then
      if not nearest_marker_point(position) then
        return error_of('invalid_position','invalid copied marker position','world.position','world.query',name)
      end
      if position.map_generation~=generation then return nearest_marker_stale(name) end
      local dx,dy,dz=position.x-x,position.y-y,position.z-z
      local squared=dx*dx+dy*dy+dz*dz
      if not best_squared or squared<best_squared then
        best_name,best_pos,best_squared=name,{x=position.x,y=position.y,z=position.z},squared
      end
    elseif type(marker_problem)~='table' then
      return error_of('world_position_unavailable','could not read the named marker','world.position','world.query',name,true)
    elseif marker_problem.code~='not_found' and marker_problem.code~='object_not_found' then
      return nil,marker_problem
    end
  end
  if not best_name then return nil end
  return {name=best_name,marker_position=best_pos,player_position={x=x,y=y,z=z},
    distance=math.sqrt(best_squared),map_generation=generation}
end
-- Compare horizontal control direction against an exact authored marker.
function std.player_facing_marker(name, min_dot, expected_class)
  if not nearest_marker_name(name) or not finite(min_dot) or min_dot < -1 or min_dot > 1
      or (expected_class~=nil and not nearest_marker_name(expected_class)) then
    return error_of('invalid_argument','expected an exact marker and a dot threshold from -1 to 1','world.position','world.query')
  end
  local scope=dluma.script_scope()
  if scope~='map' and scope~='project' then
    return error_of('scope_denied','marker facing requires project or map Lua','world.position','world.query',name)
  end
  local player_api=dluma.player
  if not player_api or type(player_api.control_forward)~='function' then
    return error_of('unsupported_capability','marker facing needs a control-object direction read','player.control_forward','player.read',name)
  end
  local sample,problem=std.nearest_named_marker({name},expected_class)
  if not sample then
    if problem then return nil,problem end
    return error_of('marker_not_found','authored marker is not available in the active map','world.position','world.query',name,true)
  end
  local generation=sample.map_generation
  local origin,marker=sample.player_position,sample.marker_position
  local dx,dz=marker.x-origin.x,marker.z-origin.z
  local distance=math.sqrt(dx*dx+dz*dz)
  local function no_direction()
    return error_of('horizontal_direction_unavailable','player or marker has no usable horizontal direction','world.position','world.query',name,true)
  end
  if distance<1e-6 then return no_direction() end
  local direction,why=player_api.control_forward()
  if dluma.map.is_current(generation)~=true or (type(direction)=='table' and direction.map_generation~=generation) then
    return nearest_marker_stale(name)
  end
  if not direction then
    if type(why)=='table' then return nil,why end
    return error_of('player_control_forward_unavailable','could not read current control direction','player.control_forward','player.read',name,true)
  end
  if not nearest_marker_point(direction) then
    return error_of('invalid_position','invalid copied control direction','player.control_forward','player.read',name)
  end
  local dx_f,dz_f=direction.x,direction.z
  local horizontal=math.sqrt(dx_f*dx_f+dz_f*dz_f)
  if horizontal<1e-6 then return no_direction() end
  local dot=math.max(-1,math.min(1,(dx*dx_f+dz*dz_f)/(distance*horizontal)))
  return {name=name,facing=dot>=min_dot,dot=dot,horizontal_distance=distance,map_generation=generation}
end
local function marker_extent(value) return finite(value) and value>=0 and value<=1000000 end
local function marker_read_apis()
  local map_api,player_api,world_api=dluma.map,dluma.player,dluma.world
  if map_api and type(map_api.current)=='function' and type(map_api.is_current)=='function'
      and player_api and type(player_api.position)=='function'
      and world_api and type(world_api.marker_position)=='function' then
    return map_api,player_api,world_api
  end
end
local function marker_read_unavailable(name)
  return error_of('unsupported_capability','marker proximity needs integrated map, player and named marker reads','world.position','world.query',name)
end
-- An inclusive X/Z cylinder with an independent Y tolerance, not a sensor.
function std.player_within_marker(name, radius, vertical_tolerance, expected_class)
  if not nearest_marker_name(name) or not marker_extent(radius) or not marker_extent(vertical_tolerance)
     or (expected_class~=nil and not nearest_marker_name(expected_class)) then
    return error_of('invalid_argument','expected an exact marker, radius, Y tolerance and optional class','world.position','world.query')
  end
  local scope=dluma.script_scope()
  if scope~='map' and scope~='project' then
    return error_of('scope_denied','marker proximity requires project or map Lua','world.position','world.query',name)
  end
  local map_api,player_api,world_api=marker_read_apis()
  if not map_api then return marker_read_unavailable(name) end
  local snapshot,problem=map_api.current()
  if snapshot==nil then
    if type(problem)=='table' then return nil,problem end
    return error_of('not_ready','marker proximity needs an active map','world.position','world.query',name,true)
  end
  local generation=type(snapshot)=='table' and snapshot.map_generation
  if math.type(generation)~='integer' or generation<=0 or generation>4294967295 then
    return error_of('invalid_host_result','invalid active map snapshot','world.position','world.query',name)
  end
  local function stale()
    return error_of('stale_map_generation','map changed during marker proximity sampling','world.position','world.query',name,true)
  end
  local function current()
    local ok,issue=map_api.is_current(generation)
    if ok==true then return true end
    if type(issue)=='table' then return nil,issue end
    return stale()
  end
  local same,issue=current()
  if not same then return nil,issue end
  local player,player_problem=player_api.position()
  same,issue=current()
  if not same then return nil,issue end
  if player==nil then
    if type(player_problem)=='table' and player_problem.code~='local_player_unavailable'
       and player_problem.code~='not_found' and player_problem.code~='object_not_found' then return nil,player_problem end
    return error_of('local_player_unavailable','could not read current player position','player.position','player.read',nil,true)
  end
  if not nearest_marker_point(player) then
    return error_of('invalid_position','invalid copied local player position','player.position','player.read')
  end
  if player.map_generation~=nil and player.map_generation~=generation then return stale() end
  local x,y,z=player.x,player.y,player.z
  local marker,marker_problem=world_api.marker_position(name,expected_class)
  same,issue=current()
  if not same then return nil,issue end
  if marker==nil then
    if type(marker_problem)~='table' then
      return error_of('marker_position_unavailable','could not read the named marker','world.position','world.query',name,true)
    end
    if marker_problem.code=='not_found' or marker_problem.code=='object_not_found' then
      return error_of('marker_not_found','authored marker is not available in the active map','world.position','world.query',name,true)
    end
    return nil,marker_problem
  end
  if not nearest_marker_point(marker) then
    return error_of('invalid_position','invalid copied marker position','world.position','world.query',name)
  end
  if marker.map_generation~=generation then return stale() end
  local dx,dz=marker.x-x,marker.z-z
  return dx*dx+dz*dz<=radius*radius and math.abs(marker.y-y)<=vertical_tolerance
end
-- Opt-in polling over the existing copied player/marker read and game timer.
local marker_watch_fields={name=true,expected_class=true,interval=true,enter_radius=true,exit_radius=true,
  enter_vertical_tolerance=true,exit_vertical_tolerance=true,on_enter=true,on_exit=true,on_error=true}
function std.watch_marker_range(options)
  local function invalid()
    return error_of('invalid_marker_range_watch','expected an exact marker, nested bounds and edge callbacks','world.position','world.query')
  end
  if type(options)~='table' then return invalid() end
  for key in next,options do if not marker_watch_fields[key] then return invalid() end end
  local name,class=options.name,options.expected_class
  local interval=options.interval
  if interval==nil then interval=0.2 end
  local enter_r,exit_r=options.enter_radius,options.exit_radius
  local enter_y,exit_y=options.enter_vertical_tolerance,options.exit_vertical_tolerance
  local on_enter,on_exit,on_error=options.on_enter,options.on_exit,options.on_error
  if not nearest_marker_name(name) or (class~=nil and not nearest_marker_name(class))
     or not finite(interval) or interval<0.1 or interval>5
     or not marker_extent(enter_r) or not marker_extent(exit_r) or exit_r<enter_r
     or not marker_extent(enter_y) or not marker_extent(exit_y) or exit_y<enter_y
     or (on_enter~=nil and type(on_enter)~='function') or (on_exit~=nil and type(on_exit)~='function')
     or (on_enter==nil and on_exit==nil) or (on_error~=nil and type(on_error)~='function') then return invalid() end
  local scope=dluma.script_scope()
  if scope~='map' and scope~='project' then
    return error_of('scope_denied','marker range requires project or map Lua','world.position','world.query',name)
  end
  if not marker_read_apis() then return marker_read_unavailable(name) end
  if not dluma.timer or type(dluma.timer.every_game)~='function' then
    return error_of('unsupported_capability','marker range requires pause-aware map timers','core.timers','game.read',name)
  end
  local inside,token=false,nil
  local function cancel()
    if not token then return false end
    local old=token
    token=nil
    return dluma.timer.cancel(old)
  end
  local function fail(ctx,problem)
    if not cancel() then return end
    if on_error and pcall(on_error,ctx,problem) then return end
    local code=type(problem.code)=='string' and problem.code:sub(1,80):gsub('%c',' ') or 'marker_range_watch_failed'
    dluma.log('warn','watch_marker_range: '..code..(on_error and ' (error reporter failed)' or ''))
  end
  local err
  token,err=dluma.timer.every_game(interval,function(ctx)
    local current,problem=std.player_within_marker(name,inside and exit_r or enter_r,inside and exit_y or enter_y,class)
    if current==nil then
      -- Unknown is neither inside nor outside; never publish an edge on it.
      if not problem.retryable then fail(ctx,problem) end
      return
    end
    if current==inside then return end
    inside=current
    local callback=on_exit
    if inside then callback=on_enter end
    if not callback then return end
    local ok,result,detail=pcall(callback,ctx,name)
    if not ok or ((result==nil or result==false) and detail~=nil) then
      if not ok or type(detail)~='table' or type(detail.code)~='string' then
        local message=not ok and type(result)=='string' and result:sub(1,512) or 'marker edge callback failed'
        local _,failure=error_of('marker_range_callback_failed',message,'world.position','world.query',name)
        detail=failure
      end
      fail(ctx,detail)
    end
  end)
  if not token then return nil,err end
  return {cancel=cancel}
end
-- Sample a moving, authored AI without claiming to drive its navigation.
local ai_range_fields={entity=true,interval=true,reach_radius=true,release_radius=true,
  vertical_tolerance=true,reach_samples=true,on_approach=true,on_reach=true,on_exit=true,on_error=true}
function std.watch_ai_player_range(options)
  local function invalid()
    return error_of('invalid_ai_player_range','expected an AI handle, nested radii and a reach callback','world.position','world.query')
  end
  if type(options)~='table' then return invalid() end
  for key in next,options do if not ai_range_fields[key] then return invalid() end end
  local entity=options.entity
  local reach,release,y=options.reach_radius,options.release_radius,options.vertical_tolerance
  local interval=options.interval
  if interval==nil then interval=0.2 end
  local approach,reached,exited,on_error=options.on_approach,options.on_reach,options.on_exit,options.on_error
  local reach_samples=options.reach_samples
  if reach_samples==nil then reach_samples=1 end
  if (type(entity)~='table' and type(entity)~='userdata')
     or not finite(interval) or interval<0.1 or interval>5
     or not marker_extent(reach) or not marker_extent(release) or release<reach
     or not marker_extent(y)
     or not finite(reach_samples) or reach_samples%1~=0 or reach_samples<1 or reach_samples>64
     or (exited~=nil and type(exited)~='function') or type(reached)~='function'
     or (approach~=nil and type(approach)~='function')
     or (on_error~=nil and type(on_error)~='function') then return invalid() end
  local scope=dluma.script_scope()
  if scope~='map' and scope~='project' then
    return error_of('scope_denied','AI range requires project or map Lua','world.position','world.query')
  end
  local ai,player_api,map_api,timer=dluma.ai,dluma.player,dluma.map,dluma.timer
  if not (ai and type(ai.inspect)=='function' and player_api and type(player_api.position)=='function'
    and map_api and type(map_api.current)=='function' and type(map_api.is_current)=='function'
    and timer and type(timer.every_game)=='function' and type(timer.cancel)=='function') then
    return error_of('unsupported_capability','AI range requires identity, position and pause-aware map timers','world.position','world.query')
  end
  local stamp,err=map_api.current()
  if not stamp then return nil,err end
  local generation=stamp.map_generation
  local token,inside,consecutive=nil,false,0
  local function cancel()
    if not token then return false end
    local old=token
    token=nil
    return timer.cancel(old)
  end
  local function current()
    if token and map_api.is_current(stamp) then return true end
    cancel()
    return false
  end
  local function failed(ctx,problem,code)
    if type(problem)~='table' or type(problem.code)~='string' then
      local _,fallback=error_of(code,'AI range could not produce a usable sample or callback result','world.position','world.query')
      problem=fallback
    end
    if problem.code=='stale_map_generation' then cancel(); return end
    if problem.retryable==true or not cancel() then return end
    if on_error and pcall(on_error,ctx,problem) then return end
    dluma.log('warn','watch_ai_player_range: '..problem.code:sub(1,80):gsub('%c',' '))
  end
  local function sample_failed(ctx,problem,code)
    if not inside then consecutive=0 end
    failed(ctx,problem,code)
  end
  token,err=timer.every_game(interval,function(ctx)
    if not current() then return end
    local identity,problem=ai.inspect(entity)
    if not current() then return end
    if not identity then sample_failed(ctx,problem,'ai_range_inspection_failed'); return end
    if identity.map_generation~=generation then cancel(); return end
    local p
    p,problem=player_api.position()
    if not current() then return end
    if not p then sample_failed(ctx,problem,'ai_range_player_position_failed'); return end
    if p.map_generation~=generation then cancel(); return end
    local a
    a,problem=entity:position()
    if not current() then return end
    if not a then sample_failed(ctx,problem,'ai_range_actor_position_failed'); return end
    if not nearest_marker_point(a) or not nearest_marker_point(p) then
      sample_failed(ctx,nil,'ai_range_invalid_position'); return
    end
    local dx,dy,dz=p.x+0.0-a.x,p.y+0.0-a.y,p.z+0.0-a.z
    local distance=math.sqrt(dx*dx+dz*dz)
    if not finite(distance) or not finite(dy) then
      sample_failed(ctx,nil,'ai_range_invalid_position'); return
    end
    local function invoke(callback)
      -- Each callback gets its own copies even on a release/approach tick.
      local ok,result,detail=pcall(callback,ctx,{
        entity=entity,map_generation=generation,
        actor={x=a.x,y=a.y,z=a.z},player={x=p.x,y=p.y,z=p.z},
        horizontal_distance=distance,vertical_offset=dy,
      })
      if not current() then return false end
      if not ok or ((result==nil or result==false) and detail~=nil) then
        failed(ctx,ok and detail or nil,'ai_range_callback_failed')
        return false
      end
      return true
    end
    local same_floor=math.abs(dy)<=y
    if inside then
      if distance<=release and same_floor then return end
      inside=false
      consecutive=0
      if exited then
        invoke(exited)
        if not current() then return end
      end
    elseif distance<=reach and same_floor then
      consecutive=math.min(reach_samples,consecutive+1)
      if consecutive>=reach_samples then
        if invoke(reached) then inside=true end
        return
      end
    else
      consecutive=0
    end
    if approach then invoke(approach) end
  end)
  if not token then return nil,err end
  return {cancel=cancel}
end
-- Resolve at most one previously selected row through the existing world API.
function std.nearest_indexed_ai(radius, exact_class)
  local ai,world,map_api=dluma.ai,dluma.world,dluma.map
  if not (ai and type(ai.nearby_indexed)=='function' and type(ai.inspect)=='function'
      and world and type(world.find)=='function' and map_api
      and type(map_api.current)=='function' and type(map_api.is_current)=='function') then
    return error_of('unsupported_capability','indexed AI handle lookup requires proximity and identity reads','world.find','world.query')
  end
  local stamp,map_problem=map_api.current()
  if not stamp then return nil,map_problem end
  local function stale(name)
    return error_of('stale_map_generation','map changed during indexed AI lookup','world.find','world.query',name,true)
  end
  local page,query_problem=ai.nearby_indexed(radius,exact_class,1)
  if not map_api.is_current(stamp) then return stale() end
  if not page then return nil,query_problem end
  if page.map_generation~=stamp.map_generation then return stale() end
  local row=page.items[1]
  if not row then return nil end
  local entity,find_problem=world.find(row.name,row.class_name)
  if not map_api.is_current(stamp) then return stale(row.name) end
  if not entity then return nil,find_problem end
  local identity,inspect_problem=ai.inspect(entity)
  if not map_api.is_current(stamp) then return stale(row.name) end
  if not identity then return nil,inspect_problem end
  if identity.map_generation~=stamp.map_generation then return stale(row.name) end
  if identity.id~=row.id or identity.name~=row.name or identity.class_name~=row.class_name then
    return error_of('indexed_ai_identity_changed','the exact name no longer resolves to the same indexed AI identity','world.find','world.query',row.name,true)
  end
  return {entity=entity,name=row.name,class_name=row.class_name,id=row.id,
    position=row.position,distance=row.distance,map_generation=page.map_generation}
end
-- Recommend a compatible script-owned save without interpreting its payload.
function std.progress_resume_choice(version, ordered_checkpoints)
  local function invalid()
    return error_of('invalid_progress_resume_query',
      'expected a positive schema version and 1..64 distinct checkpoints in authored order','storage.mod','storage.mod')
  end
  if not finite(version) or version<1 or version>2147483647 or version%1~=0
      or type(ordered_checkpoints)~='table' then return invalid() end
  local rank_by_checkpoint,count,last={},0,0
  for rank,checkpoint in next,ordered_checkpoints do
    if math.type(rank)~='integer' or rank<1 or rank>64
      or type(checkpoint)~='string' or #checkpoint<1 or #checkpoint>64
      or checkpoint:find('%c') or utf8.len(checkpoint)==nil
      or rank_by_checkpoint[checkpoint] then return invalid() end
    rank_by_checkpoint[checkpoint]=rank
    count,last=count+1,math.max(last,rank)
  end
  if count==0 or count~=last then return invalid() end
  local rows,problem=std.progress_summaries()
  if not rows then return nil,problem end
  local best,best_rank
  for _,row in ipairs(rows) do
    local rank=rank_by_checkpoint[row.checkpoint]
    if row.version==version and rank and
        (not best or rank>best_rank or (rank==best_rank and row.id<best.id)) then
      best,best_rank=row,rank
    end
  end
  if not best then return nil end
  return {id=best.id,version=best.version,checkpoint=best.checkpoint,rank=best_rank}
end
-- Verify one authored arrival attempt; never invoke an engine movement route.
local arrival_fields={name=true,expected_class=true,radius=true,vertical_tolerance=true,
  interval=true,timeout=true,on_done=true}
function std.await_marker_arrival(options)
  local function invalid()
    return error_of('invalid_marker_arrival','expected an exact marker, arrival bounds, timeout and a completion callback',
      'world.position','world.query')
  end
  if type(options)~='table' then return invalid() end
  for key in next,options do if not arrival_fields[key] then return invalid() end end
  local name,class,radius,height=options.name,options.expected_class,options.radius,options.vertical_tolerance
  local interval,timeout,on_done=options.interval,options.timeout,options.on_done
  if interval==nil then interval=0.2 end
  if not nearest_marker_name(name) or (class~=nil and not nearest_marker_name(class))
     or not marker_extent(radius) or not marker_extent(height)
     or not finite(interval) or interval<0.1 or interval>5
     or not finite(timeout) or timeout<0.1 or timeout>60 or type(on_done)~='function' then return invalid() end
  local map_api=marker_read_apis()
  if not map_api then return marker_read_unavailable(name) end
  local timers=dluma.timer
  if not timers or type(timers.after_game)~='function' or type(timers.every_game)~='function'
     or type(timers.cancel)~='function' or type(readiness_generation)~='function' then
    return error_of('unsupported_capability','marker arrival requires pause-aware map timers','core.timers','game.read',name)
  end
  local stamp,problem=map_api.current()
  if not stamp then return nil,problem end
  local generation,lifetime=readiness_generation()
  local function current()
    local now,now_lifetime=readiness_generation()
    return lifetime~=nil and generation==stamp.map_generation and now==generation and now_lifetime==lifetime
      and map_api.is_current(stamp)==true
  end
  local initially_inside,initial_problem=std.player_within_marker(name,radius,height,class)
  if not current() then
    return error_of('stale_map_generation','map changed while arming marker arrival','world.position','world.query',name,true)
  end
  if initially_inside==nil then return nil,initial_problem end
  if initially_inside then
    return error_of('already_at_destination','start outside the destination bounds before triggering the portal',
      'world.position','world.query',name)
  end

  local active,poll,deadline=true,nil,nil
  local function cancel()
    if not active then return false end
    active=false
    local cancelled_poll=poll and timers.cancel(poll) or false
    local cancelled_deadline=deadline and timers.cancel(deadline) or false
    poll,deadline=nil,nil
    return cancelled_poll or cancelled_deadline
  end
  local function sample(ctx,at_deadline)
    if not active then return end
    if not current() then cancel(); return end
    local inside,issue=std.player_within_marker(name,radius,height,class)
    if not current() then cancel(); return end
    local status
    if inside then status='arrived'
    elseif inside==nil and not issue.retryable then status='failed'
    elseif at_deadline then status=inside==nil and 'unavailable' or 'timed_out'
    else return end
    cancel()
    local result={status=status,name=name,map_generation=generation,error=issue}
    if inside then result.same_floor=true end
    local ok,reason=pcall(on_done,ctx,result)
    if not ok then
      local detail=type(reason)=='string' and reason:sub(1,240):gsub('%c',' ') or 'callback raised an error'
      dluma.log('warn','await_marker_arrival callback failed: '..detail)
    end
  end
  -- Reserve the deadline first: when both timers are due on one update the
  -- final sample settles the attempt before the poll can sample again.
  deadline,problem=timers.after_game(game_delay_at_least(timeout),function(ctx) sample(ctx,true) end)
  if not deadline then return nil,problem end
  poll,problem=timers.every_game(game_delay_at_least(interval),function(ctx) sample(ctx,false) end)
  if not poll then cancel(); return nil,problem end
  return {cancel=cancel}
end

-- Pure authored skill data. This never mutates the stock skill manager.
-- The host passes a private plain-table predicate; plain Lua fixtures instead
-- run the source with normal base functions before embedding it.
local skill_plain_table = ...
if not skill_plain_table then
  local base_getmetatable = getmetatable
  skill_plain_table = function(value)
    return type(value)=='table' and base_getmetatable~=nil and base_getmetatable(value)==nil
  end
end
do
  local tree_keys={id=true,label=true,skills=true}
  local node_keys={id=true,label=true,description=true,icon=true,cost=true,max_rank=true,requires=true,action=true}
  local function invalid(code,message,name)
    return error_of(code,message,'std.skill_tree',nil,name)
  end
  local function shape(v,keys)
    if not skill_plain_table(v) then return false end
    for k in next,v do if not keys[k] then return false end end
    return true
  end
  local function list_size(v,limit)
    if not skill_plain_table(v) then return nil end
    local n,m=0,0
    for k in next,v do
      if type(k)~='number' or k<1 or k>limit or k%1~=0 then return nil end
      n=n+1
      if k>m then m=k end
    end
    if n~=m then return nil end
    return n
  end
  local function id(v,qualified)
    if type(v)~='string' or #v>96 then return false end
    if qualified then return v:match('^[a-zA-Z0-9_][a-zA-Z0-9_.%-]*:[a-zA-Z0-9_][a-zA-Z0-9_.%-]*$')~=nil end
    return v:match('^[a-zA-Z0-9_][a-zA-Z0-9_.%-]*$')~=nil
  end
  local function text(v,limit)
    return type(v)=='string' and #v>0 and #v<=limit and not v:find('%c')
  end
  local function bounded_integer(n,lo,hi)
    return finite(n) and n>=lo and n<=hi and n%1==0
  end
  local function compile(tree)
    if not shape(tree,tree_keys) or not id(tree.id,true) or not text(tree.label,128) then
      return invalid('invalid_skill_tree','expected a namespaced tree ID, label and a dense skill list')
    end
    local n=list_size(tree.skills,128)
    if not n or n==0 then return invalid('invalid_skill_tree','expected 1-128 skills',tree.id) end
    local out={id=tree.id,label=tree.label,skills={}}
    local by={}
    for i=1,n do
      local v=tree.skills[i]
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
  function std.compile_skill_tree(tree)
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
  local function plan_unlock(compiled,by,ranks,points,skill)
    if not id(skill) or not by[skill] then return invalid('unknown_skill','skill does not exist in this tree') end
    local next_ranks,issue=copy_skill_ranks(compiled,by,ranks,points)
    if not next_ranks then return nil,issue end
    local node=by[skill]
    local old_rank=next_ranks[skill] or 0
    if old_rank>=node.max_rank then return invalid('skill_max_rank','skill is already at maximum rank',skill) end
    for _,need in ipairs(node.requires) do
      if not next_ranks[need] then return invalid('skill_prerequisite_missing','unlock the prerequisite first: '..need,skill) end
    end
    if points<node.cost then return invalid('skill_points_insufficient','not enough points',skill) end
    next_ranks[skill]=old_rank+1
    return {tree_id=compiled.id,skill_id=skill,rank=old_rank+1,cost=node.cost,
      points=points-node.cost,ranks=next_ranks,action=node.action}
  end
  -- Return a proposed next state, not an unlock or a native action invocation.
  function std.plan_skill_unlock(tree,ranks,points,skill)
    local compiled,by=compile(tree)
    if not compiled then return nil,by end
    return plan_unlock(compiled,by,ranks,points,skill)
  end
  -- Banked XP is independent for each custom tree. No calls alter stock
  -- progression or invent a native acquisition event.
  function std.new_skill_progression(tree,costs,saved)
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
    -- Bind authored controls, not their native instances. The owner refreshes
    -- after awarding XP and invalidates if the HUD rebuilds its controls.
    local function bind_xp_bar(paths,set_fill,visibility)
      local size=list_size(paths,128)
      if not size or size==0 or type(set_fill)~='function' then
        return invalid('invalid_skill_xp_bar','expected 1-128 authored control paths and a fill setter',compiled.id)
      end
      local controls,seen={},{}
      for i=1,size do
        local path=paths[i]
        if type(path)~='string' or #path==0 or #path>255 or path:find('[%c]') or seen[path] then
          return invalid('invalid_skill_xp_bar','expected unique nonempty control paths',compiled.id)
        end
        controls[i],seen[path]=path,true
      end
      local bar,applied,busy={},{},false
      function bar.invalidate()
        if busy then return invalid('skill_xp_bar_busy','this bar is already updating',compiled.id) end
        applied={}
        return true
      end
      function bar.refresh()
        if busy then return invalid('skill_xp_bar_busy','this bar is already updating',compiled.id) end
        local fill=fraction()*size
        local updates=0
        for i=1,size do
          local value=math.max(0,math.min(1,fill-i+1))
          if visibility then value=value>=0.5 end
          if applied[i]~=value then
            busy=true
            local called,ok,issue=pcall(set_fill,controls[i],value)
            busy=false
            if not called or not ok then
              applied[i]=nil
              if called and issue then return nil,issue end
              return invalid('skill_xp_bar_update_failed','fill setter failed for '..controls[i],compiled.id)
            end
            applied[i]=value
            updates=updates+1
          end
        end
        return updates
      end
      return bar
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
  function std.new_skill_rank_watcher(skill,max_rank,callback)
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
        local ok=pcall(callback,{kind=kind,skill_id=skill,generation=generation,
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
  function std.new_skill_session(tree,ranks,points)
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
      local ran,outcome=pcall(handler,{tree_id=compiled.id,skill_id=skill,rank=rank})
      busy=false
      if not ran then return invalid('skill_use_failed','the custom skill use handler raised an error',skill) end
      if outcome==false then return invalid('skill_use_rejected','the custom skill use handler declined this use',skill) end
      return {tree_id=compiled.id,skill_id=skill,rank=rank}
    end
    local function propose(skill)
      local ok,issue=available()
      if not ok then return nil,issue end
      if id(skill) and disabled[skill] then
        return invalid('skill_disabled','this custom skill is disabled for this session',skill)
      end
      local plan,failure=plan_unlock(compiled,by,owned,points,skill)
      if not plan then return nil,failure end
      local handler=overrides[skill] or (plan.action and handlers[plan.action])
      if plan.action and not handler then
        return invalid('skill_action_missing','bind this skill action before unlocking it',plan.action)
      end
      return plan,handler
    end
    function session.preview_unlock(skill)
      local plan,issue=propose(skill)
      if not plan then return nil,issue end
      return plan
    end
    function session.unlock(skill)
      local plan,handler=propose(skill)
      if not plan then return nil,handler end
      if handler then
        local target=plan.action or skill
        busy=true
        local ran,outcome=pcall(handler,{tree_id=plan.tree_id,skill_id=plan.skill_id,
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
    local progression=std.new_skill_progression(tree,costs,progress)
    if not progression or progress==nil then return bad_save() end
    local xp=progression.snapshot()
    if skills.tree_id~=xp.tree_id then return bad_save() end
    local session=std.new_skill_session(tree,skills.ranks,skills.points)
    if not session then return bad_save() end
    return {progression=xp,skills=session.snapshot()}
  end
  function std.encode_skill_save(tree,costs,progress,skills)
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
  function std.decode_skill_save(tree,costs,data)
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
end
return { std=std, cond=cond, flow=flow, xui=xui, install_mod=install_mod }
