local mod=dluma.mod()
local mode=dluma.current_project()
local updates,edges={},{}
local timer_fired,retired_timer=0,0
local edge_token, replace
local function edge(ctx,paused)
    assert(type(paused)=='boolean' and ctx.game_paused==paused and ctx.map=='DemoMap')
    edges[#edges+1]=tostring(paused)
    if mode=='mutation' and #edges==1 then
        assert(mod:off(edge_token))
        replace=assert(mod:on_game_pause_changed(function(other,value)
            assert(other.game_paused==value)
            edges[#edges+1]='replacement:'..tostring(value)
        end))
    end
    if mode=='timer' and paused then
        assert(dluma.timer.cancel(retired_timer),'pause edge executes before due timers')
    end
end
if mode=='blocked' then
    local token,err=mod:on_game_pause_changed(edge)
    assert(token==nil and err.code=='permission_denied' and err.permission=='game.read')
else
    edge_token=assert(mod:on_game_pause_changed(edge))
end

if mode=='timer' then
    assert(dluma.timer.after(0.15,function(ctx)
        assert(ctx.game_paused==nil,'timer callbacks do not carry an update sample')
        timer_fired=timer_fired+1
    end))
    retired_timer=assert(dluma.timer.after(0.15,function() error('pause listener did not cancel') end))
end
if mode~='edge_only' then
    mod:on_update(function(ctx,dt)
        assert(math.abs(dt-0.1)<1e-8,'legacy delta must not change')
        updates[#updates+1]=tostring(ctx.game_paused)
    end)
end
mod:on_map_load(function(ctx) assert(ctx.game_paused==nil) end)
mod:on_map_unload(function(ctx) assert(ctx.game_paused==nil) end)
mod:on_key("119",function(ctx,pressed)
    assert(ctx.game_paused==nil and pressed==true,'normal key callback shape unchanged')
    local expected_updates={
        normal='false,false,true,true,false', unknown='false,true,nil,false,true,nil,false',
        map='false,true,false,nil,false,true', blocked='nil,nil',
        timer='false,true', mutation='false,true,false', old_host='nil,nil',
        spoof='false,true', edge_only='', generation='false,true,false,true,false',
    }
    local expected_edges={
        normal='true,false', unknown='true,true', map='false,true',
        blocked='',timer='true',mutation='true,replacement:false',
        old_host='',spoof='true',edge_only='true,false',generation='false,false',
    }
    assert(table.concat(updates,',')==expected_updates[mode],
           mode..' update samples: '..table.concat(updates,','))
    assert(table.concat(edges,',')==expected_edges[mode],
           mode..' edge samples: '..table.concat(edges,','))
    if mode=='timer' then assert(timer_fired==1) end
    dluma.log('info','fixture-ok')
end)
return mod
