local listeners, bindings, calls, values = {}, {}, {}, {
    toggle_key=119, target_a='radar', target_b='health', screen='HUD.xui'
}
local next_id, fail_show = 0, false
local mod = {}
for _,name in ipairs({'on_load','on_config_changed','on_unload','on_map_unload'}) do
    mod[name]=function(_,fn) listeners[name]=fn end
end
function mod:on_key(key,fn) next_id=next_id+1; bindings[next_id]={key=key,fn=fn}; return next_id end
function mod:off(id) assert(bindings[id]); bindings[id]=nil; return true end
local function record(op,target,screen)
    calls[#calls+1]={op,target,screen}
    if op=='show' and fail_show then return nil,{code='not_found'} end
    return true
end
dluma={mod=function() return mod end, log=function() end,
 configuration={get=function(k) return values[k] end},hud={}}
for _,op in ipairs({'show','hide','reset'}) do dluma.hud[op]=function(a,b) return record(op,a,b) end end
local path=assert(arg[1]); assert(loadfile(path))()
local function press(key,down)
    for _,b in pairs(bindings) do if b.key==key then b.fn({},down) end end
end
listeners.on_load()
press('119',false); assert(#calls==0)
press('119',true); assert(#calls==2 and calls[1][1]=='hide' and calls[2][1]=='show')
press('119',true); assert(#calls==4 and calls[3][1]=='reset' and calls[4][1]=='reset')
values.toggle_key=120; listeners.on_config_changed({}, {key='toggle_key'})
press('119',true); assert(#calls==4)
press('120',true); assert(#calls==6)
values.target_a='Group/Child'; listeners.on_config_changed({}, {key='target_a'})
assert(#calls==8 and calls[7][2]=='radar')
press('120',true); assert(calls[9][2]=='Group/Child')
listeners.on_map_unload(); assert(#calls==12)
fail_show=true; press('120',true); assert(#calls==16 and calls[15][1]=='reset')
fail_show=false; values.target_b=values.target_a; press('120',true); assert(#calls==16)
listeners.on_unload(); assert(next(bindings)==nil)
print('XUI keybind behavior: 10 scenarios passed')
