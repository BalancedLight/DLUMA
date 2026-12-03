-- Run with Lua (or texlua) from the repository root. Native inputs are
-- controlled here; the shipped Lua stdlib and its callback logic are real.
local g, player, actor, fault, tasks, warnings, seq
local function reset()
    g, player, actor, fault, tasks, warnings, seq = 17, {4,0,0}, {0,0,0}, nil, {}, 0, 0
end
reset()
local A = {}
function A:position()
    if fault=='actor' then return nil, {code='not_ready',retryable=true} end
    if fault=='changed' then g=g+1 end
    return {x=actor[1],y=actor[2],z=actor[3]}
end
dluma = {
    hud = {},
    _source_fingerprint = function() return 17 end,
    script_scope = function() return 'map' end,
    log = function(level) assert(level=='warn'); warnings=warnings+1 end,
    map = {
        current = function() return {map_generation=g} end,
        is_current = function(stamp) return stamp.map_generation==g end,
    },
    ai = {inspect=function(entity)
        assert(entity==A)
        if fault=='fatal' then return nil,{code='wrong_object_class'} end
        if fault=='stale' then return nil,{code='stale_map_generation',retryable=true} end
        return {map_generation=g}
    end},
    player = {position=function()
        if fault=='player' then return nil,{code='not_ready',retryable=true} end
        return {x=player[1],y=player[2],z=player[3],map_generation=g}
    end},
    timer = {
        every_game=function(interval,cb)
            assert(interval==0.2)
            seq=seq+1
            tasks[seq]=cb
            return seq
        end,
        cancel=function(token)
            local found=tasks[token]~=nil
            tasks[token]=nil
            return found
        end,
    },
}
local std=assert(loadfile('src/dlw_lua54_stdlib.lua'))().std
assert(type(std.watch_ai_player_range)=='function','missing AI/player range watcher')
local function tick()
    local tick_generation=g
    for i=1,seq do if tasks[i] then tasks[i]({map_generation=tick_generation}) end end
end
local function setup(edit)
    local events={}
    local o={
        entity=A, reach_radius=2, release_radius=3, vertical_tolerance=1,
        on_approach=function(ctx,s)
            assert(ctx.map_generation==g and s.entity==A and s.map_generation==g)
            assert(s.player~=s.actor)
            assert(s.player.x==player[1] and s.actor.x==actor[1] and s.actor.y==actor[2])
            events[#events+1]='A'
        end,
        on_reach=function(ctx,s)
            assert(ctx.map_generation==g and s.entity==A and s.map_generation==g)
            assert(s.horizontal_distance<=2 and math.abs(s.vertical_offset)<=1)
            events[#events+1]='R'
        end,
    }
    if edit then edit(o) end
    return events,std.watch_ai_player_range(o)
end
-- Read the moving actor, reject a different floor, and don't retrigger
-- in the dead band. Later separation rearms the reach callback.
local events,h=setup()
assert(h); tick()
actor={2,2,0}; tick()
actor={2,1,0}; tick()
actor={1.5,1,0}; tick()
actor={1,0,0}; tick()
actor={0.9,0,0}; tick()
player={2,0,0}; tick()
assert(table.concat(events)=='AARAR')
assert(h:cancel() and not h:cancel()); tick()
assert(table.concat(events)=='AARAR')

-- Missing data must not fabricate an exit/re-entry; never deliver stale-map samples.
reset(); events,h=setup()
player={2,0,0}; tick()
fault='actor'; tick()
fault='player'; tick()
fault=nil; tick()
fault='changed'; tick()
fault=nil; tick()
assert(table.concat(events)=='R' and not h:cancel() and warnings==0)

-- Cancel only this watcher on a terminal fault; report it once.
reset(); local reports=0
events,h=setup(function(o) o.on_error=function(_,err)
    assert(err.code=='wrong_object_class'); reports=reports+1
end end)
local other=assert(dluma.timer.every_game(0.2,function() reports=reports+10 end))
fault='fatal'; tick(); tick()
assert(reports==21 and #events==0 and not h:cancel() and dluma.timer.cancel(other))

-- Retry a reach callback only if it explicitly declines retryably.
reset(); local attempts=0
events,h=setup(function(o) o.on_reach=function()
    attempts=attempts+1
    if attempts==1 then return nil,{code='not_ready',retryable=true} end
end end)
player={1,0,0}; tick(); tick(); tick()
assert(attempts==2 and h:cancel())

-- A callback fault logs once and retires this watcher, not the script.
reset(); events,h=setup(function(o) o.on_reach=function() error('callback broke') end end)
player={1,0,0}; tick(); tick()
assert(warnings==1 and not h:cancel())

-- Malformed options can't register work; a retired actor isn't retried forever.
reset()
local _,value,err=setup(function(o) o.release_radius=1 end)
assert(not value and err.code=='invalid_ai_player_range' and seq==0)
events,h=setup()
fault='stale'; tick()
assert(#events==0 and not h:cancel() and warnings==0)
print('PASS AI/player range: moving samples, floor/hysteresis, unready data, stale map and actor, callback retries/faults, cancellation and validation')


-- Optional wind-up counts consecutive valid running samples. An unreadable
-- sample before reach resets the count; it never fabricates an exit.
reset(); local observed={}
events,h=setup(function(o)
    o.reach_samples=3
    o.on_reach=function(_,s) observed[#observed+1]='reach'; assert(s.horizontal_distance==1) end
    o.on_exit=function(_,s) observed[#observed+1]='exit'; assert(s.horizontal_distance>3 or math.abs(s.vertical_offset)>1) end
end)
assert(h)
player={1,0,0}; tick(); tick()
assert(#observed==0)
fault='player'; tick(); fault=nil
tick(); tick(); assert(#observed==0)
tick(); assert(table.concat(observed,',')=='reach')
fault='actor'; tick(); fault=nil
player={2.5,0,0}; tick(); assert(#observed==1)
player={1,2,0}; tick(); tick(); assert(table.concat(observed,',')=='reach,exit')
player={1,0,0}; tick(); tick(); tick(); assert(table.concat(observed,',')=='reach,exit,reach')
player={4,0,0}; tick(); assert(table.concat(observed,',')=='reach,exit,reach,exit')
assert(h:cancel())

-- Leaving the inner range before reach resets the wind-up; an exit callback
-- is not triggered if the player never completed reach.
reset(); local fires,exits=0,0
events,h=setup(function(o)
    o.reach_samples=2
    o.on_reach=function() fires=fires+1 end
    o.on_exit=function() exits=exits+1 end
end)
player={1,0,0}; tick()
player={2.5,0,0}; tick()
player={1,0,0}; tick(); assert(fires==0 and exits==0)
tick(); assert(fires==1 and exits==0)
fault='changed'; tick(); assert(exits==0 and not h:cancel())

-- The exit callback can cancel its own watcher without a subsequent approach.
reset(); local calls=0
events,h=setup(function(o)
    o.on_exit=function() calls=calls+1; assert(h:cancel()) end
end)
player={1,0,0}; tick()
player={4,0,0}; tick(); tick()
assert(calls==1 and table.concat(events)=='R')

-- Retryable exit failures do not repeat edge notifications or stop other work.
reset(); calls=0
events,h=setup(function(o)
    o.on_exit=function()
        calls=calls+1
        return nil,{code='not_ready',retryable=true}
    end
end)
player={1,0,0}; tick(); player={4,0,0}; tick(); tick()
assert(calls==1 and table.concat(events)=='RAA' and warnings==0)
assert(h:cancel())

-- Bad options don't register a timer.
reset()
for _,bad in ipairs({0,1.5,65,math.huge,'3'}) do
    local _,result,problem=setup(function(o) o.reach_samples=bad end)
    assert(not result and problem.code=='invalid_ai_player_range' and seq==0)
end
local _,result,problem=setup(function(o) o.on_exit=true end)
assert(not result and problem.code=='invalid_ai_player_range' and seq==0)
print('PASS AI/player wind-up samples and exit callbacks')
