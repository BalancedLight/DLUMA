local mod=dluma.mod()
local mode=dluma.current_project()
local tracker
local contract='example.quest:start_intro'
local function code(expected,value,err)
    assert(value==nil and err and err.code==expected,'expected '..expected..', got '..tostring(err and err.code))
end
local function read_authored()
    local r=assert(tracker:latest())
    assert(r.contract_id==contract and r.provider=='example.quest' and r.handler=='start_intro')
    assert(r.quest_id=='DemoQuest' and r.phase_id=='DemoPhase' and r.sequence==42)
    assert(r.map_generation==17 and r.runtime_kind==1 and r.shared_context==false)
    assert(r.wait==2.5 and r.completion=='stock_timed_wait' and r.local_peer)
    assert(r.binding_hash==string.rep('a',64) and r.arguments==nil)
    r.phase_id='changed locally'
    assert(tracker:latest().phase_id=='DemoPhase')
end
mod:on_map_load(function(ctx)
    if ctx.map_generation~=17 then return end
    if mode=='invalid' then
        code('invalid_phase_trace',mod:track_phase({},contract))
        code('invalid_phase_trace',mod:track_phase(ctx,'bad\0:key'))
        code('invalid_phase_trace',mod:track_phase(ctx,'missing_colon'))
        code('invalid_phase_trace',mod:track_phase(ctx,'mod:'))
        code('invalid_phase_trace',mod:track_phase(ctx,'mod:handler:extra'))
        return
    end
    if mode=='legacy' then
        assert(mod:observe_quest_phase(contract,function(current,phase)
            assert(current.map_generation==17 and phase.wait==2.5)
            assert(phase.quest_id=='DemoQuest' and phase.phase_id=='DemoPhase')
            assert(phase.map_generation==17 and phase.runtime_kind==1 and phase.shared_context==false)
            assert(pcall(function() phase.phase_id='mutated' end)==false)
            dluma.log('info','raw-observed')
        end))
        return
    end
    local err
    tracker,err=mod:track_phase(ctx,contract)
    if mode=='blocked' then code('permission_denied',tracker,err); return end
    if mode=='unsupported' then code('unsupported_capability',tracker,err); return end
    if mode=='quota' or mode=='quota_second' then code('callback_limit',tracker,err); return end
    assert(tracker and tracker:status()=='waiting' and tracker:latest()==nil)
end)
mod:on_update(function()
    local now=dluma.clock.monotonic_ms()
    if now==1100 then
        if mode=='live' or mode=='cancel' or mode=='unload' or mode=='reload' then
            assert(tracker:status()=='observed')
            read_authored()
            if mode=='cancel' then
                assert(tracker:cancel() and not tracker:cancel())
                assert(tracker:status()=='cancelled' and tracker:latest()==nil)
            end
        end
        return
    end
    if now~=1200 then return end
    if mode=='live' then
        local r=assert(tracker:latest())
        assert(r.sequence==43 and r.shared_context and r.runtime_kind==2)
        assert(r.quest_id=='' and r.phase_id=='' and r.binding_hash=='')
        assert(r.completion=='fire_and_forget' and r.wait==0)
    elseif mode=='unload' or mode=='reload' then
        assert(tracker:status()=='scope_ended' and tracker:latest()==nil)
    elseif mode=='cancel' then
        assert(tracker:status()=='cancelled' and tracker:latest()==nil)
    else
        assert(not tracker)
    end
    dluma.log('info','fixture-ok')
end)
return mod
