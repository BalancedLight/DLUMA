local mod=dluma.mod()
local mode=dluma.current_project()
if mode:sub(1,9)=='cooldown_' then
    local cooldown=dluma.std.cooldown_game
    assert(type(cooldown)=='function','missing cooldown_game helper')
    local ran,other=0,0
    local handle
    local function reject(code,value,err)
        assert(value==nil and err and err.code==code,
               'expected '..code..', got '..tostring(err and err.code))
    end
    local function hit() ran=ran+1 end
    local function never() error('rejected cooldown ran') end
    if mode=='cooldown_edge' then
        handle=assert(cooldown(0.2,function(...)
            local values=table.pack(...)
            assert(values.n==4 and values[1]=='event' and values[2]==nil and values[3]==false and values[4]==nil)
            hit()
            assert(handle:trigger('reentrant')==false)
        end))
        assert(handle:trigger('event',nil,false,nil) and ran==1)
        assert(handle:trigger('discard')==false and ran==1)
        mod:on_key('117',function() assert(handle:trigger('still cooling')==false and ran==1) end)
        mod:on_key('118',function()
            assert(ran==1,'queued callback ran')
            assert(handle:trigger('event',nil,false,nil) and ran==2)
        end)
    elseif mode=='cooldown_pause' then
        handle=assert(cooldown(0.2,hit))
        assert(handle:trigger() and ran==1)
        mod:on_key('117',function() assert(handle:trigger()==false and ran==1) end)
        mod:on_key('118',function()
            assert(ran==1,'pause replayed work')
            assert(handle:trigger() and ran==2)
        end)
    elseif mode=='cooldown_reload' then
        local pending,idle
        mod:on_map_load(function(ctx)
            if not pending then
                pending=assert(cooldown(0.05,hit))
                idle=assert(cooldown(0.05,never))
                assert(pending:trigger() and ran==1)
            else
                assert(ctx.map=='DemoMap' and ctx.map_generation==17)
                reject('stale_map_generation',pending:trigger())
                reject('stale_map_generation',idle:trigger())
                handle=assert(cooldown(0.05,hit))
                assert(handle:trigger() and ran==2)
            end
        end)
        mod:on_map_unload(function()
            reject('stale_map_generation',pending:trigger())
            -- Do not touch idle here: it still must reject on a later load.
        end)
    elseif mode=='cooldown_unload' then
        handle=assert(cooldown(0.01,hit))
        assert(handle:trigger() and ran==1)
        mod:on_unload(function()
            reject('stale_map_generation',handle:trigger())
        end)
    elseif mode=='cooldown_faults' then
        local authored={code='fixture_refused',message='effect was not applied'}
        handle=assert(cooldown(0.05,function(value)
            hit()
            if value=='throw' then error('fixture fault') end
            if value=='author' then return false,authored end
        end))
        local value,err=handle:trigger('throw')
        reject('cooldown_callback_failed',value,err)
        assert(err.message:find('fixture fault',1,true) and handle:trigger('not eligible')==false)
        assert(dluma.timer.every_game(0.05,function() other=other+1 end))
        mod:on_key('117',function()
            local accepted,problem=handle:trigger('author')
            assert(accepted==nil and problem==authored and handle:trigger()==false)
        end)
        mod:on_key('118',function() assert(handle:trigger('recover')) end)
    elseif mode=='cooldown_denied' then
        handle=assert(cooldown(0.05,never))
        reject('permission_denied',handle:trigger())
    elseif mode=='cooldown_quota' then
        handle=assert(cooldown(0.05,hit))
        local wall=assert(dluma.timer.after(30,never))
        reject('timer_limit',handle:trigger())
        assert(ran==0 and dluma.timer.cancel(wall))
        assert(handle:trigger() and ran==1 and handle:trigger()==false)
    elseif mode=='cooldown_invalid' then
        for _,t in ipairs({math.huge,0/0,0.009,86401,'1'}) do
            reject('invalid_cooldown',cooldown(t,never))
        end
        reject('invalid_cooldown',cooldown(1,nil))
    end
    mod:on_key('119',function()
        local expected={cooldown_edge=2,cooldown_pause=2,cooldown_reload=2,
                        cooldown_unload=1,cooldown_faults=3,cooldown_quota=1}
        assert(ran==(expected[mode] or 0),mode..': '..ran)
        if mode=='cooldown_faults' then assert(other==3) end
        dluma.log('info','fixture-ok')
    end)
    return mod
end
if mode:sub(1,9)=='debounce_' then
    local debounce=dluma.std.debounce_game
    assert(type(debounce)=='function','missing debounce_game helper')
    local fired, failures, other = {}, 0, 0
    local handle
    local function reject(code,value,issue)
        assert(value==nil and issue and issue.code==code,
            'expected '..code..', got '..tostring(issue and issue.code))
    end
    local function never() error('retired or rejected debounce ran') end
    local function schedule(h,...)
        assert(h:trigger(...))
    end
    if mode=='debounce_latest' then
        handle=assert(debounce(0.2,function(...)
            local args=table.pack(...)
            assert(args.n==4 and args[1]=='latest' and args[2]==nil and args[3]==false and args[4]==nil)
            fired[#fired+1]='latest'
        end))
        schedule(handle,'old')
        mod:on_key('117',function()
            assert(#fired==0)
            schedule(handle,'latest',nil,false,nil)
            reject('invalid_debounce_arguments',handle:trigger(table.unpack({},1,17)))
        end)
        mod:on_key('118',function() assert(#fired==0) end)
    elseif mode=='debounce_pause' then
        handle=assert(debounce(0.2,function(value) fired[#fired+1]=value end))
        schedule(handle,'old')
        mod:on_key('117',function()
            assert(#fired==0)
            schedule(handle,'new')
        end)
        mod:on_key('118',function() assert(#fired==0) end)
    elseif mode=='debounce_cancel' then
        handle=assert(debounce(0.05,function(value) fired[#fired+1]=value end))
        schedule(handle,'old')
        assert(handle:cancel() and not handle:cancel())
        mod:on_key('117',function()
            assert(#fired==0)
            schedule(handle,'new')
        end)
    elseif mode=='debounce_reload' or mode=='debounce_reload_same_generation' then
        local old
        mod:on_map_load(function(ctx)
            if not old then
                old=assert(debounce(0.05,never))
                schedule(old,'old')
                return
            end
            assert(ctx.map=='DemoMap')
            reject('stale_map_generation',old:trigger('still old'))
            handle=assert(debounce(0.05,function() fired[#fired+1]='new' end))
            schedule(handle,'new')
        end)
        mod:on_map_unload(function()
            assert(not old:cancel())
        end)
    elseif mode=='debounce_unload' then
        handle=assert(debounce(0.05,never))
        schedule(handle)
        mod:on_unload(function()
            assert(not handle:cancel())
            reject('stale_map_generation',handle:trigger())
        end)
    elseif mode=='debounce_faults' then
        local fault={code='fixture_rejected'}
        handle=assert(debounce(0.05,function(value)
            if value=='one' then
                schedule(handle,'two')
                error('fixture failure')
            elseif value=='two' then
                schedule(handle,'three')
                return nil,fault
            end
            fired[#fired+1]=value
        end,function(issue)
            if failures==0 then
                assert(issue.code=='debounce_callback_failed' and issue.message:find('fixture failure',1,true))
            else
                assert(issue==fault)
            end
            failures=failures+1
        end))
        schedule(handle,'one')
        assert(dluma.timer.every_game(0.05,function() other=other+1 end))
    elseif mode=='debounce_denied' then
        handle=assert(debounce(0.05,never))
        reject('permission_denied',handle:trigger())
        assert(not handle:cancel())
    elseif mode=='debounce_invalid' then
        for _,t in ipairs({math.huge,0/0,0,0.009,86401,'1'}) do
            reject('invalid_debounce',debounce(t,never))
        end
        reject('invalid_debounce',debounce(1,nil))
        reject('invalid_debounce',debounce(1,never,false))
    end
    mod:on_key('119',function()
        local expected={debounce_latest='latest',debounce_pause='new',debounce_cancel='new',
                        debounce_reload='new',debounce_reload_same_generation='new',debounce_faults='three'}
        assert(table.concat(fired,',')==(expected[mode] or ''),mode..': '..table.concat(fired,','))
        if mode=='debounce_faults' then assert(failures==2 and other==3) end
        dluma.log('info','fixture-ok')
    end)
    return mod
end
if mode:sub(1,8)=='chooser_' then
    local choose=dluma.std.periodic_choice
    assert(type(choose)=='function','missing periodic_choice helper')
    local fired,failures,wall,other=0,0,0,0
    local handle
    local function opt(cb,low,high,on_error)
        return {choices={cb},min_seconds=low,max_seconds=high,on_error=on_error}
    end
    local function error_is(wanted,value,problem)
        assert(value==nil and problem and problem.code==wanted,
               'expected '..wanted..', got '..tostring(problem and problem.code))
    end
    local function never() error('retired choice ran') end
    if mode=='chooser_pause' then
        handle=assert(choose(opt(function() fired=fired+1 end,0.2,0.2)))
        assert(dluma.timer.every(0.2,function() wall=wall+1 end))
        mod:on_key('117',function() assert(fired==0 and wall>0) end)
        mod:on_key('118',function() assert(fired==1) end)
    elseif mode=='chooser_range' then
        local last,chosen,elapsed=1001,{},{}
        local function cb(wanted)
            return function(ctx,index)
                assert(ctx.map_generation==17 and ctx.map=='DemoMap' and index==wanted)
                local now=dluma.clock.monotonic_ms()
                local dt=now-last
                assert(dt>=13 and dt<=37,'sampled interval out of range: '..dt)
                fired=fired+1
                elapsed[dt]=true
                chosen[index]=true
                last=now
            end
        end
        local choices={cb(1),cb(2),cb(3)}
        handle=assert(choose({choices=choices,min_seconds=0.013,max_seconds=0.037}))
        choices[2]=never -- The handle owns a detached list.
        mod:on_key('117',function()
            local distinct=0
            for _ in pairs(elapsed) do distinct=distinct+1 end
            assert(fired>=8 and distinct>1 and chosen[1] and chosen[2] and chosen[3])
        end)
    elseif mode=='chooser_cancel' then
        local cancelled=assert(choose(opt(never,0.01,0.01)))
        assert(cancelled:cancel() and not cancelled:cancel())
        handle=assert(choose(opt(function()
            fired=fired+1
            assert(handle:cancel() and not handle:cancel())
        end,0.01,0.01)))
    elseif mode=='chooser_reload' then
        mod:on_map_load(function(ctx)
            if ctx.map_generation==17 then
                handle=assert(choose(opt(never,0.05,0.05)))
            else
                assert(ctx.map_generation==18 and ctx.map=='DemoMap')
                assert(not handle:cancel())
                handle=assert(choose(opt(function(current)
                    assert(current.map_generation==18)
                    fired=fired+1
                end,0.05,0.05)))
            end
        end)
        mod:on_map_unload(function() assert(not handle:cancel()) end)
        mod:on_key('117',function() assert(fired==0) end)
    elseif mode=='chooser_script_unload' then
        handle=assert(choose(opt(never,0.05,0.05)))
        mod:on_unload(function() assert(not handle:cancel()) end)
    elseif mode=='chooser_faults' then
        local throws,typed
        throws=assert(choose(opt(function() error('fixture choice fault') end,0.05,0.05,
            function(ctx,problem,index)
                assert(ctx.map_generation==17 and index==1)
                assert(problem.code=='periodic_choice_failed' and problem.message:find('fixture choice fault',1,true))
                assert(not throws:cancel())
                failures=failures+1
            end)))
        local sentinel={code='fixture_action_failed',message='authored action rejected'}
        typed=assert(choose(opt(function() return nil,sentinel end,0.05,0.05,
            function(_,problem,index)
                assert(problem==sentinel and index==1 and not typed:cancel())
                failures=failures+1
            end)))
        -- Bare false is an authored skip, not a failure.
        handle=assert(choose(opt(function() fired=fired+1; return false end,0.05,0.05)))
        assert(dluma.timer.every_game(0.05,function() other=other+1 end))
        assert(dluma.timer.every(0.05,function() wall=wall+1 end))
    elseif mode=='chooser_log' then
        assert(choose(opt(function() error({}) end,0.05,0.05)))
        assert(choose(opt(function() error('fixture') end,0.05,0.05,function() error('reporter') end)))
        assert(dluma.timer.every_game(0.05,function() other=other+1 end))
    elseif mode=='chooser_rearm_limit' then
        handle=assert(choose(opt(function()
            fired=fired+1
            assert(dluma.timer.after(0.06,function() wall=wall+1 end))
        end,0.05,0.05,function(_,problem,index)
            assert(problem.code=='timer_limit' and index==nil and not handle:cancel())
            failures=failures+1
        end)))
    elseif mode=='chooser_invalid' then
        local expected='invalid_periodic_choice'
        error_is(expected,choose(false))
        error_is(expected,choose({choices={never},min_seconds=1,max_seconds=2,unexpected=true}))
        for _,opts in ipairs({opt(never,nil,2),opt(never,1,nil),opt(never,0.009,1),
            opt(never,2,1),opt(never,1,86401),opt(never,0/0,1),opt(never,'1',2),
            opt(never,0.0101,0.0102),opt(never,1,2,true),opt(false,1,2),
            {choices={[2]=never},min_seconds=1,max_seconds=2},
            {choices={[1]=never,named=never},min_seconds=1,max_seconds=2}}) do
            error_is(expected,choose(opts))
        end
        local wide={}
        for i=1,17 do wide[i]=never end
        error_is(expected,choose({choices=wide,min_seconds=1,max_seconds=2}))
        -- Decimal seconds with millisecond-boundary floating-point roundoff.
        assert(assert(choose(opt(never,1.001,1.001))):cancel())
        assert(assert(choose(opt(never,86400,86400))):cancel())
    elseif mode=='chooser_denied' then
        error_is('permission_denied',choose(opt(never,0.1,0.1)))
    elseif mode=='chooser_no_map' then
        local value,problem=choose(opt(never,0.1,0.1))
        error_is('not_ready',value,problem)
        assert(problem.retryable)
    elseif mode=='chooser_global' then
        error_is('scope_denied',choose(opt(never,0.1,0.1)))
    elseif mode=='chooser_editor' then
        error_is('unsupported_context',choose(opt(never,0.1,0.1)))
    elseif mode=='chooser_quota' then
        assert(dluma.timer.after(20,never))
        error_is('timer_limit',choose(opt(never,0.1,0.1)))
    end
    mod:on_key('119',function()
        if mode=='chooser_pause' then assert(fired==2)
        elseif mode=='chooser_range' then assert(fired>=8)
        elseif mode=='chooser_cancel' or mode=='chooser_reload' then assert(fired==1)
        elseif mode=='chooser_faults' then assert(failures==2 and fired==3 and other==3 and wall==4)
        elseif mode=='chooser_log' then assert(other==3)
        elseif mode=='chooser_rearm_limit' then assert(fired==1 and failures==1 and wall==1)
        else assert(fired==0 and failures==0) end
        dluma.log('info','fixture-ok')
    end)
    return mod
end
assert(type(dluma.timer.after_game)=='function' and type(dluma.timer.every_game)=='function',
       'pause-aware timer constructors missing')
local fired,wall=0,0
local token
local function hit(ctx)
    assert(ctx.map=='DemoMap' and ctx.map_generation>0)
    fired=fired+1
end
local function should_not_run() error('retired or blocked timer ran') end
local function reject(fn,code,retryable)
    local result,err=fn(0.1,should_not_run)
    assert(result==nil and err.code==code and err.retryable==retryable,
           tostring(err and err.code))
end
if mode=='repeat' then
    token=assert(dluma.timer.every_game(0.2,hit))
    assert(dluma.timer.every(0.2,function() wall=wall+1 end))
    mod:on_key('117',function() assert(fired==0 and wall>0) end)
    mod:on_key('118',function() assert(fired==1) end)
elseif mode=='initial' then
    token=assert(dluma.timer.after_game(0.1,hit))
    mod:on_key('117',function() assert(fired==0) end)
elseif mode=='unknown' then
    token=assert(dluma.timer.after_game(0.3,hit))
    mod:on_key('117',function() assert(fired==0) end)
    mod:on_key('118',function() assert(fired==0) end)
elseif mode=='lifecycle' then
    token=assert(dluma.timer.every_game(0.1,should_not_run))
    assert(dluma.timer.after(0.3,function() wall=wall+1 end))
    mod:on_map_unload(function()
        assert(not dluma.timer.cancel(token),'game timer stays listed into unload')
        reject(dluma.timer.after_game,'not_ready',true)
    end)
    mod:on_key('117',function() reject(dluma.timer.after_game,'not_ready',true) end)
    mod:on_map_load(function()
        assert(not mod:off(token) and wall==1,'old game token or lost wall timer')
        token=assert(dluma.timer.after_game(0.1,hit))
    end)
    mod:on_key('118',function() assert(type(token)=='number' and fired==0) end)
elseif mode=='same_generation_load' or mode=='generation' or mode=='unload' or
       mode=='different_initial_map' or mode=='different_initial_project' or mode=='second_announcement' then
    token=assert(dluma.timer.after_game(0.1,should_not_run))
    mod:on_key('117',function() reject(dluma.timer.every_game,'not_ready',true) end)
elseif mode=='schedule_midframe' then
    mod:on_key('117',function() token=assert(dluma.timer.after_game(0.01,hit)) end)
    mod:on_key('118',function() assert(fired==0,'timer charged pre-creation wall time') end)
elseif mode=='hitch' then
    assert(dluma.timer.after_game(0.3,hit))
    token=assert(dluma.timer.every_game(0.1,function() wall=wall+1 end))
    mod:on_key('117',function() assert(fired==0 and wall==1,'hitch cap / no catch-up') end)
    mod:on_key('118',function() assert(fired==1 and wall==2) end)
elseif mode=='replace' then
    token=assert(dluma.timer.after_game(0.1,function()
        assert(dluma.timer.cancel(token))
        token=assert(dluma.timer.after_game(0.1,hit))
    end))
elseif mode=='siblings' then
    local cancelled, replacement
    token=assert(dluma.timer.after_game(0.1,function(ctx)
        hit(ctx)
        assert(dluma.timer.cancel(cancelled),'due sibling could not be cancelled')
        replacement=assert(dluma.timer.after_game(0.1,hit))
    end))
    cancelled=assert(dluma.timer.after_game(0.1,should_not_run))
    assert(dluma.timer.after_game(0.1,function() wall=wall+1 end))
    mod:on_key('117',function()
        assert(fired==1 and wall==1 and type(replacement)=='number',
               'cancelled sibling ran or replacement charged the old frame')
        assert(not mod:off(cancelled),'stale sibling token cancelled replacement')
    end)
    mod:on_key('118',function()
        assert(fired==2 and wall==1 and not mod:off(replacement))
    end)
elseif mode=='same_name_due' then
    local visits, old_a, old_b=0
    mod:on_map_load(function(ctx)
        visits=visits+1
        if visits==1 then
            old_a=assert(dluma.timer.after_game(0.1,should_not_run))
            old_b=assert(dluma.timer.every_game(0.1,should_not_run))
        else
            assert(visits==2 and ctx.map=='DemoMap' and ctx.map_generation==17)
            assert(not dluma.timer.cancel(old_a) and not mod:off(old_b))
            token=assert(dluma.timer.after_game(0.1,hit))
        end
    end)
    mod:on_map_unload(function()
        assert(not mod:off(old_a) and not dluma.timer.cancel(old_b))
        reject(dluma.timer.after_game,'not_ready',true)
    end)
    mod:on_key('117',function() assert(fired==0 and visits==2) end)
elseif mode=='owner_swap' then
    local observed_generation, from_load, from_map
    local function from(ctx)
        assert(ctx.map_generation==observed_generation and ctx.project=='owner_swap')
        hit(ctx)
    end
    -- Production hands the new script its incoming map before running the
    -- chunk and on_load. All three successful schedule calls must survive.
    token=assert(dluma.timer.after_game(0.1,from))
    mod:on_load(function(ctx)
        observed_generation=ctx.map_generation
        from_load=assert(dluma.timer.after_game(0.1,from))
    end)
    mod:on_map_load(function(ctx)
        assert(ctx.map=='DemoMap' and ctx.map_generation==observed_generation)
        from_map=assert(dluma.timer.after_game(0.1,from))
    end)
    mod:on_map_unload(function()
        assert(not mod:off(token) and not mod:off(from_load) and not mod:off(from_map))
        reject(dluma.timer.after_game,'not_ready',true)
    end)
    mod:on_key('117',function()
        assert(fired==0,'old owner or fresh timer fired before an elapsed interval')
        dluma.log('info','owner-not-fired')
    end)
    mod:on_key('118',function()
        assert(fired==3,'fresh owner expected all three timers; got '..fired)
        assert(not mod:off(token) and not mod:off(from_load) and not mod:off(from_map))
        dluma.log('info','fixture-ok')
    end)
elseif mode=='legacy' then
    assert(dluma.timer.after(0.2,hit))
    token=assert(dluma.timer.every(0.1,function() wall=wall+1 end))
    -- An unknown/paused stream has no effect on wall-clock timers.
elseif mode=='cancel_paused' then
    token=assert(dluma.timer.after_game(0.2,should_not_run))
    mod:on_key('117',function() assert(mod:off(token)) end)
elseif mode=='old_host' then
    token=assert(dluma.timer.after_game(0.1,should_not_run))
    assert(dluma.timer.after(0.1,hit))
elseif mode=='no_map' then
    mod:on_key('117',function() reject(dluma.timer.after_game,'not_ready',true) end)
elseif mode=='blocked' then
    local no,err=dluma.timer.after_game(0.1,should_not_run)
    assert(not no and err.code=='permission_denied' and err.permission=='game.read')
    token=assert(dluma.timer.after(0.1,should_not_run))
    assert(mod:off(token))
elseif mode=='editor' then
    reject(dluma.timer.after_game,'unsupported_context',false)
    token=assert(dluma.timer.after(0.1,should_not_run))
    assert(dluma.timer.cancel(token))
elseif mode=='quota' then
    token=assert(dluma.timer.every_game(0.1,should_not_run))
    local second=assert(dluma.timer.after(0.1,should_not_run))
    local nil_token,err=dluma.timer.after_game(0.1,should_not_run)
    assert(not nil_token and err.code=='timer_limit')
    assert(mod:off(token))
    assert(not dluma.timer.cancel(token))
    assert(dluma.timer.cancel(assert(dluma.timer.after_game(0.1,should_not_run))))
    assert(dluma.timer.cancel(second))
elseif mode=='validation' then
    for _,seconds in ipairs({-1,0,0.009,86400.1,math.huge,0/0}) do
        assert(not pcall(dluma.timer.after_game,seconds,should_not_run))
    end
    assert(not pcall(dluma.timer.every_game,0.1,false))
else
    error('unknown fixture')
end
mod:on_key('119',function()
    local expected={repeat_=2,initial=1,unknown=1,lifecycle=1,schedule_midframe=1,
                    hitch=1,replace=1,siblings=2,same_name_due=1,legacy=1,old_host=1}
    assert(fired==(expected[mode=='repeat' and 'repeat_' or mode] or 0),
           mode..' firing count '..fired)
    if mode=='hitch' or mode=='legacy' then assert(wall==3) end
    if mode=='repeat' or mode=='legacy' or mode=='hitch' or mode=='old_host' then
        assert(dluma.timer.cancel(token))
    elseif token and mode~='blocked' and mode~='editor' and mode~='quota' then
        assert(not mod:off(token),'timer should have retired')
    end
    dluma.log('info','fixture-ok')
end)
return mod
