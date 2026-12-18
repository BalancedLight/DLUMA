-- Offline sample integration with the real watcher, rank registry and button.
local sample_path = (arg and arg[1]) or 'examples/skills-purchase-trial/main.lua'
local function fixture()
    local cb, logs = {}, {}
    local state={value=0, current=true, timer_cancelled=0, opens=0, cancels=0, accepts=0}
    local map={map='dluma_api_lab',project='fixture',map_generation=7}
    dluma={hud={},_source_fingerprint=function() return 7 end,
        map={current=function() return map end,is_current=function(value) return state.current and value==map end},
        player={get_skill_rank=function(id)
            assert(id=='DLUMAApiLabRunnerSlot7')
            if type(state.value)=='string' then return nil,{code=state.value} end
            return state.value
        end},
        timer={every_game=function(delay,fn) assert(delay==0.25); state.tick=fn; return 1 end,
            cancel=function(token) assert(token==1); state.timer_cancelled=state.timer_cancelled+1; return true end},
        log=function(_,message) logs[#logs+1]=message end}
    local api=assert(loadfile('src/dlw_lua54_stdlib.lua'))()
    dluma.std,dluma.xui=api.std,api.xui
    local original=dluma.xui.new_project_purchase_button
    dluma.xui.new_project_purchase_button=function(...)
        local button,problem=original(...)
        if not button then return nil,problem end
        local open,accept,cancel=button.open,button.accept,button.cancel
        button.open=function(...) state.opens=state.opens+1; return open(...) end
        button.accept=function(...) state.accepts=state.accepts+1; return accept(...) end
        button.cancel=function(...) state.cancels=state.cancels+1; return cancel(...) end
        return button
    end
    local mod={}
    function mod:on_map_load(fn) cb.load=fn end
    function mod:on_map_unload(fn) cb.unload=fn end
    dluma.mod=function() return mod end
    assert(loadfile(sample_path))()
    local function actions()
        local count=0
        for _,message in ipairs(logs) do
            if message:find('named action lab:second-wind-purchased count=1',1,true) then count=count+1 end
        end
        return count
    end
    return state,cb,actions
end

-- A zero baseline prepares the ticket; unchanged samples do not execute it.
do
    local s,cb,actions=fixture()
    cb.load(); s.tick(); s.tick()
    assert(s.opens==1 and s.accepts==0 and actions()==0)
    s.value=1; s.tick()
    assert(s.accepts==1 and actions()==1 and s.timer_cancelled==1)
    s.tick(); assert(actions()==1 and s.accepts==1)
end

-- A learned initial baseline stops without treating it as a purchase.
do
    local s,cb,actions=fixture()
    s.value=1; cb.load(); s.tick()
    assert(s.opens==0 and actions()==0 and s.timer_cancelled==1)
end

-- A transient gap cancels the ticket. The next sample is a new baseline;
-- no rank advance is inferred across unavailable observations.
do
    local s,cb,actions=fixture()
    cb.load(); s.tick(); s.value='not_ready'; s.tick()
    assert(s.cancels==1 and s.accepts==0)
    s.value=1; s.tick()
    assert(actions()==0 and s.timer_cancelled==1)
end

-- A fresh zero after a transient gap can establish a new safe baseline.
do
    local s,cb,actions=fixture()
    cb.load(); s.tick(); s.value='not_ready'; s.tick()
    s.value=0; s.tick(); assert(s.opens==2 and s.cancels==1 and actions()==0)
    s.value=1; s.tick(); assert(s.accepts==1 and actions()==1)
end

-- Permanent unsupported/missing reads, stale maps and unload cancel work.
for _,case in ipairs({'unsupported_capability','not_found','stale','unload'}) do
    local s,cb,actions=fixture()
    cb.load(); s.tick()
    if case=='unload' then cb.unload()
    elseif case=='stale' then s.current=false; s.tick()
    else s.value=case; s.tick() end
    assert(s.cancels==1 and s.accepts==0 and actions()==0 and s.timer_cancelled==1)
end

do
    local s,cb,actions=fixture()
    s.value='not_found'; cb.load(); s.tick()
    assert(s.opens==0 and s.cancels==0 and actions()==0 and s.timer_cancelled==1)
end

print('PASS skills purchase trial')
