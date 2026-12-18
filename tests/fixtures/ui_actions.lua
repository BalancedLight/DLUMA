-- Contract tests for the Lua router using a synthetic host, not Player input.
local generation = 1
local subscriptions, closed = {}, 0
local subscribe_mode
local remove_failures=0
local early_result
local status = {Alpha=true, Beta=true}
local host = {}
function host.status(screen)
  if screen == 'Loading' then return nil, 'not_ready' end
  if not status[screen] then return nil, 'unsupported' end
  return generation
end
function host.subscribe(screen, control, epoch, listener, retire)
  if subscribe_mode == 'fail' then return nil, 'not_ready' end
  if subscribe_mode == 'throw' then error('subscribe failed') end
  local record = {screen=screen, control=control, generation=epoch, listener=listener, retire=retire}
  subscriptions[#subscriptions+1] = record
  local active = true
  if subscribe_mode == 'early' then early_result=listener(screen,control,epoch,7) end
  if subscribe_mode == 'retire' then retire() end
  return function()
    if remove_failures>0 then remove_failures=remove_failures-1; return false end
    if active then active=false; closed=closed+1 end
    return true
  end
end

dluma = {hud={}, _ui_action_host=host, _source_fingerprint=function() return 7 end}
local xui=assert(loadfile('src/dlw_lua54_stdlib.lua'))().xui
assert(dluma._ui_action_host == nil)
local unavailable=assert(xui.action_status('MenuSkills.xui'))
assert(unavailable.available == false and unavailable.reason == 'unsupported')
local loading=assert(xui.action_status('Loading'))
assert(loading.available == false and loading.reason == 'not_ready')
local available=assert(xui.action_status('Alpha'))
assert(available.available == true and available.generation == 1)
local invalid, invalid_error=xui.action_status('')
assert(invalid == nil and type(invalid_error)=='table')

local events={}
local first=assert(xui.bind_action('Alpha','/root/Open','mod:open',function(action,event)
  events[#events+1]={action=action,event=event}
end))
local second=assert(xui.bind_action('Beta','/root/Close','mod:close',function(action,event)
  events[#events+1]={action=action,event=event}
end))
local a,b=subscriptions[1],subscriptions[2]
local duplicate,duplicate_error=xui.bind_action('Alpha','/root/Open','mod:other',function() end)
assert(duplicate == nil and type(duplicate_error)=='table')
local bad,bad_error=xui.bind_action('Alpha','/root/Other','unqualified',function() end)
assert(bad == nil and type(bad_error)=='table')
assert(a.listener('Inventory','/root/Open',1,1)==false)
assert(a.listener('alpha','/root/Open',1,1)==false)
assert(a.listener('Alpha','/root/open',1,1)==false)
assert(a.listener('Alpha','/root/Open',2,1)==false)
assert(a.listener('Alpha','/root/Open',1,1)==true)
assert(a.listener('Alpha','/root/Open',1,1)==false)
assert(a.listener('Alpha','/root/Open',1,3)==true)
assert(a.listener('Alpha','/root/Open',1,2)==false)
assert(b.listener('Beta','/root/Close',1,1)==true)
assert(#events==3 and events[1].action=='mod:open' and events[3].action=='mod:close')
assert(events[1].event.screen=='Alpha' and events[1].event.control=='/root/Open')
assert(events[1].event.generation==1 and events[1].event.serial==1)

assert(first.close())
assert(first.close())
assert(closed==1 and a.listener('Alpha','/root/Open',1,2)==false)
local replacement=assert(xui.bind_action('Alpha','/root/Open','mod:again',function() end))
local c=subscriptions[3]
c.retire()
assert(c.listener('Alpha','/root/Open',1,3)==false)
assert(replacement.close())
generation=2
assert(b.listener('Beta','/root/Close',1,2)==false)
b.retire()
assert(second.close())

local nested, called = nil, 0
local reentrant=assert(xui.bind_action('Alpha','/root/Reentrant','mod:reentrant',function()
  called=called+1
  nested=subscriptions[#subscriptions].listener('Alpha','/root/Reentrant',2,9)
end))
local d=subscriptions[#subscriptions]
assert(d.listener('Alpha','/root/Reentrant',2,9)==true)
assert(called==1 and nested==false)
assert(reentrant.close())

local throwing=assert(xui.bind_action('Beta','/root/Throw','mod:throw',function() error('failure') end))
local e=subscriptions[#subscriptions]
local ok=pcall(e.listener,'Beta','/root/Throw',2,10)
assert(ok)
assert(e.listener('Beta','/root/Throw',2,10)==false)
assert(throwing.close())

subscribe_mode='fail'
local rejected,rejection=xui.bind_action('Alpha','/root/Failed','mod:fail',function() end)
assert(rejected==nil and type(rejection)=='table')
subscribe_mode='throw'
local thrown,throw_issue=xui.bind_action('Alpha','/root/Failed','mod:throw',function() end)
assert(thrown==nil and type(throw_issue)=='table')
subscribe_mode='retire'
local retired,issue=xui.bind_action('Alpha','/root/Retired','mod:retire',function() end)
assert(retired==nil and type(issue)=='table')
subscribe_mode=nil
local recovered=assert(xui.bind_action('Alpha','/root/Retired','mod:recovered',function() end))
assert(recovered.close())
subscribe_mode='early'
local early_calls=0
local early=assert(xui.bind_action('Alpha','/root/Early','mod:early',function() early_calls=early_calls+1 end))
assert(early_result==false and early_calls==0)
assert(subscriptions[#subscriptions].listener('Alpha','/root/Early',2,7)==true)
assert(early_calls==1 and early.close())
subscribe_mode=nil

local removable=assert(xui.bind_action('Alpha','/root/Remove','mod:remove',function() end))
local removable_record=subscriptions[#subscriptions]
remove_failures=1
local removed_once,remove_issue=removable.close()
assert(removed_once==nil and type(remove_issue)=='table')
assert(removable_record.listener('Alpha','/root/Remove',2,4)==false)
assert(removable.close() and removable.close())
local after_remove=assert(xui.bind_action('Alpha','/root/Remove','mod:new',function() end))
assert(after_remove.close())

local unload_callbacks, removed={},{}
local mod={}
function mod:on_map_unload(callback)
  local token=#unload_callbacks+1
  unload_callbacks[token]=callback
  return token
end
function mod:off(token) removed[token]=true; return true end
-- The independent module reload supplies its own host for this VM.
dluma._ui_action_host=host
local api=assert(loadfile('src/dlw_lua54_stdlib.lua'))()
api.install_mod(mod)
local unload_binding=assert(api.xui.bind_action('Alpha','/root/Unload','mod:unload',function() end))
local pending=subscriptions[#subscriptions]
assert(#unload_callbacks>0)
local before_unload=closed
unload_callbacks[#unload_callbacks]()
assert(closed==before_unload+1 and removed[#unload_callbacks])
assert(pending.listener('Alpha','/root/Unload',2,11)==false)
assert(unload_binding.close())

-- A failed unload registration must disarm the listener immediately.
-- If its native removal fails too, a later bind can finish the cleanup.
function mod:on_map_unload() error('owner retired') end
remove_failures=1
local missed,setup_error=api.xui.bind_action('Alpha','apply','mod:preview',function() error('stale') end)
assert(missed==nil and setup_error.code=='ui_action_host_error')
local failed_record=subscriptions[#subscriptions]
assert(failed_record.listener('Alpha','apply',2,1)==false)
function mod:on_map_unload(handler) unload_callbacks[2]=handler; return 2 end
local rebound=assert(api.xui.bind_action('Alpha','apply','mod:preview',function() end))
assert(rebound.close())
print('ui action router contract passed')
