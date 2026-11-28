local mod=dluma.mod()
local wait_ready=dluma.std.wait_ready
local mode=assert(dluma.current_project())
local request
assert(dluma._readiness_generation==nil,'private scope reader must not be exported')
if mode=='reload_budget_timer' or mode=='reload_budget_callback' then
    local old,live
    local ran,old_calls,live_calls=0,0,0
    local function busy(value)
        -- Distinct callbacks share the normal frame budget, as in Player.
        return function()
            local total=0
            for i=1,4400 do total=total+i end
            ran=ran+value
            assert(total>0)
        end
    end
    for i=1,5 do assert(mod:on_map_unload(busy(1))) end
    mod:on_map_load(function(ctx)
        if ctx.map_generation==17 then
            old=assert(wait_ready(ctx,function()
                old_calls=old_calls+1
                return 'old-map'
            end,function() error('retired waiter completed') end,{interval=5,timeout=8}))
        end
    end)
    mod:on_update(function(ctx)
        if ctx.map_generation~=18 then return end
        if not live then
            -- First viable new frame: old waiter must not occupy the only
            -- timer slot just because its authored cleanup could not run.
            assert(ran==4,'unload fixture must exhaust the real pump budget')
            local e
            live,e=wait_ready(ctx,function() return 'new-map' end,function(current,value)
                assert(current.map_generation==18 and current.map=='SameRoom' and value=='new-map')
                live_calls=live_calls+1
            end,{interval=0.05,timeout=1})
            assert(live,'new map waiter not accepted: '..tostring(e and e.code))
            assert(old:status()=='scope_ended' and not old:cancel())
        elseif dluma.clock.monotonic_ms()>=1300 then
            assert(old_calls==0 and live_calls==1 and live:status()=='ready')
            dluma.log('info','fixture-ok')
        end
    end)
    return mod
end
if mode=='reload_normal' then
    local old,live,previous_ctx
    local old_probes,live_probes,ready=0,0,0
    mod:on_load(function(ctx)
        previous_ctx=ctx
        old=assert(wait_ready(ctx,function()
            old_probes=old_probes+1
            return false
        end,function() error('retired owner is not ready') end,{interval=0.1}))
    end)
    mod:on_map_unload(function(ctx)
        -- An author callback can directly observe retirement even when it
        -- precedes the waiter's ordinary unload callback.
        assert(old:status()=='scope_ended' and not old:cancel())
        local attempt,problem=wait_ready(ctx,function() return true end,function() end)
        assert(attempt==nil and problem.code=='invalid_readiness_context')
    end)
    mod:on_map_load(function(ctx)
        if ctx.map_generation==17 then
            assert(old:status()=='pending','first matching announcement must not retire')
            return
        end
        assert(ctx.map_generation==18 and ctx.map==previous_ctx.map)
        local stale,problem=wait_ready(previous_ctx,function() return true end,function() end)
        assert(stale==nil and problem.code=='invalid_readiness_context')
        live=assert(wait_ready(ctx,function() live_probes=live_probes+1; return true end,
            function(current,value)
                assert(current.map_generation==18 and value)
                ready=ready+1
            end,{interval=0.1}))
    end)
    mod:on_update(function(ctx)
        if ctx.map_generation==18 and dluma.clock.monotonic_ms()>=1400 then
            assert(old_probes==1 and live_probes==1 and ready==1)
            assert(live:status()=='ready' and old:status()=='scope_ended')
            dluma.log('info','fixture-ok')
        end
    end)
    return mod
end
if mode=='cancel_during_probe' then
    local mine,sibling,replacement
    local probes,ready=0,0
    local function forbidden() error('cancelled waiter ran or completed') end
    mod:on_map_load(function(ctx)
        mine=assert(wait_ready(ctx,function(current)
            probes=probes+1
            assert(mine:cancel() and not mine:cancel())
            assert(sibling:cancel() and not sibling:cancel())
            replacement=assert(wait_ready(current,function() return 'fresh' end,function(next_ctx,value)
                assert(next_ctx.map_generation==17 and value=='fresh')
                ready=ready+1
            end,{interval=0.1,on_error=forbidden}))
            return 'would have succeeded'
        end,forbidden,{interval=0.1,on_error=forbidden}))
        sibling=assert(wait_ready(ctx,forbidden,forbidden,{interval=0.1,on_error=forbidden}))
    end)
    mod:on_update(function()
        if dluma.clock.monotonic_ms()==1100 then
            assert(probes==1 and ready==0 and replacement:status()=='pending')
        elseif dluma.clock.monotonic_ms()==2200 then
            assert(probes==1 and ready==1 and replacement:status()=='ready')
            assert(mine:status()=='cancelled' and sibling:status()=='cancelled')
            dluma.log('info','fixture-ok')
        end
    end)
    return mod
end
local probes,ready,failures,legacy=0,0,0,0
local original_problem={code='fixture_missing_object',message='specific source problem',retryable=false}
local function ready_callback(ctx,value)
    assert(mode=='ready' or mode=='hitch')
    assert(ctx.map_generation==17 and ctx.map=='SameRoom')
    assert(request:status()=='ready')
    assert(value.ready==true and value.reason=='third read')
    ready=ready+1
end
local function probe(ctx)
    probes=probes+1
    assert(ctx.map_generation==17)
    if mode=='ready' or mode=='hitch' then
        if probes==1 then return false end
        if probes==2 then return nil,{code='fixture_waiting',retryable=true} end
        assert(probes==3)
        return {ready=true,reason='third read'}
    elseif mode=='terminal' then
        return nil,original_problem
    elseif mode=='throws' then
        error('fixture thrown error')
    end
    return nil
end
local function on_error(ctx,problem)
    failures=failures+1
    assert(ctx.map_generation==17 and ctx.map=='SameRoom')
    if mode=='timeout' then
        assert(problem.code=='readiness_timeout' and request:status()=='timed_out')
    elseif mode=='terminal' then
        assert(problem==original_problem and request:status()=='failed')
    elseif mode=='throws' then
        assert(problem.code=='readiness_probe_failed' and request:status()=='failed')
    else
        error('unexpected terminal callback')
    end
end
local function code(expected,value,err)
    assert(value==nil and err and err.code==expected,'expected '..expected..', got '..tostring(err and err.code))
end
mod:on_map_load(function(ctx)
    if mode=='invalid' then
        code('invalid_readiness_context',wait_ready({},probe,ready_callback))
        code('invalid_readiness_context',wait_ready({map='Other',project=ctx.project,map_generation=17},probe,ready_callback))
        code('invalid_readiness_request',wait_ready(ctx,false,ready_callback))
        code('invalid_readiness_request',wait_ready(ctx,probe,ready_callback,false))
        code('invalid_readiness_request',wait_ready(ctx,probe,ready_callback,{interval=0/0}))
        code('invalid_readiness_request',wait_ready(ctx,probe,ready_callback,{interval=1,timeout=1}))
        code('invalid_readiness_request',wait_ready(ctx,probe,ready_callback,{on_error=true}))
        return
    end
    if mode=='legacy' then
        assert(dluma.timer.after(0.1,function() legacy=legacy+1 end))
        return
    end
    if mode=='timer_limit' then assert(dluma.timer.after(20,function() error('should not fire') end)) end
    local detail
    request,detail=wait_ready(ctx,probe,ready_callback,{
        interval=0.1,timeout=mode=='timeout' and 0.35 or 5,on_error=on_error,
    })
    if mode=='callback_limit' then
        code('callback_limit',request,detail)
        assert(dluma.timer.after(20,function() error('should not fire') end),
            'a failed unload registration must release its timer slot')
        return
    end
    if mode=='timer_limit' then code('timer_limit',request,detail); return end
    assert(request and request:status()=='pending', tostring(detail and detail.code))
    if mode=='cancel' then
        assert(request:cancel() and not request:cancel())
        local watcher=assert(mod:on_map_unload(function() error('should not fire') end),
            'cancellation must release its unload registration')
        assert(mod:off(watcher))
    end
end)
mod:on_update(function()
    local now=dluma.clock.monotonic_ms()
    if mode=='hitch' and now==1900 then assert(probes==2,'a hitch must not burst retries') end
    if now~=2200 then return end
    if mode=='ready' or mode=='hitch' then
        assert(probes==3 and ready==1 and failures==0 and request:status()=='ready')
    elseif mode=='timeout' then
        assert(probes==3 and ready==0 and failures==1 and request:status()=='timed_out')
    elseif mode=='terminal' or mode=='throws' then
        assert(probes==1 and ready==0 and failures==1 and request:status()=='failed')
    elseif mode=='cancel' then
        assert(probes==0 and ready==0 and failures==0 and request:status()=='cancelled')
    elseif mode=='unload' then
        assert(probes==1 and ready==0 and failures==0 and request:status()=='scope_ended')
    elseif mode=='generation' then
        assert(probes==1 and ready==0 and failures==0 and request:status()=='scope_ended')
    elseif mode=='invalid' or mode=='callback_limit' or mode=='timer_limit' then
        assert(probes==0 and ready==0 and failures==0 and not request)
    elseif mode=='legacy' then
        assert(legacy==1 and not request)
    else
        error('unknown fixture mode '..mode)
    end
    dluma.log('info','fixture-ok')
end)
return mod
