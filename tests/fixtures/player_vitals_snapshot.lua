local mod = dluma.mod()
local mode = dluma.current_project()
if mode:sub(1,6)=='skill_' then
    if mode=='skill_invalid' then
        for _, id in ipairs({'', string.rep('x',129), 'bad\0id'}) do
            local value, problem = dluma.player.get_skill_rank(id)
            assert(value == nil and problem.code == 'invalid_argument')
        end
    else
        local value, problem = dluma.player.get_skill_rank('step')
        local expected = {skill_zero=0, skill_learned=1}
        if expected[mode] then
            assert(value == expected[mode] and problem == nil)
        else
            local codes = {skill_missing='not_found', skill_unavailable='unsupported_capability',
                skill_stale='stale_map_generation', skill_denied='permission_denied'}
            assert(value == nil and problem.code == codes[mode], problem and problem.code)
        end
    end
    return mod
end
if mode:sub(1,6)=='watch_' then
    local watch=dluma.std.watch_player_alive
    assert(type(watch)=='function','missing watch_player_alive helper')
    local edges,errors,ticks='',0,0
    local handle
    local function error_is(code,value,problem)
        assert(value==nil and problem and problem.code==code,
            'expected '..code..', got '..tostring(problem and problem.code))
    end
    local function never() error('unexpected player-life transition') end
    local function bind(generation)
        handle=assert(watch{
            interval=0.1,
            on_change=function(sample,previous)
                assert(sample.map_generation==generation and type(previous)=='boolean' and previous~=sample.alive)
                assert(sample.max_health==140 and (sample.alive or sample.health==10))
                edges=edges..(sample.alive and 'A' or 'D')
                if mode=='watch_cancel' then
                    assert(handle:cancel() and not handle:cancel())
                elseif mode=='watch_fault' then
                    error('fixture edge fault')
                elseif mode=='watch_return' then
                    return nil,{code='edge_rejected'}
                end
                sample.alive=not sample.alive -- Detached; cannot corrupt the next baseline.
            end,
            on_error=function(problem)
                assert(not handle:cancel(),'only the failed watcher stops')
                local expected={
                    watch_fault='player_alive_callback_failed',watch_return='edge_rejected',
                    watch_terminal='script_owner_inactive',watch_denied='permission_denied',
                }
                assert(problem.code==expected[mode],problem.code)
                if mode=='watch_fault' then assert(problem.message:find('fixture edge fault',1,true)) end
                errors=errors+1
            end
        })
    end
    if mode=='watch_invalid' then
        for _,opts in ipairs({
            false,{}, {on_change=false}, {on_change=never,on_error=false},
            {on_change=never,interval=0.09}, {on_change=never,interval=5.01},
            {on_change=never,interval=0/0}, {on_change=never,unknown=true},
        }) do error_is('invalid_player_alive_watch',watch(opts)) end
    elseif mode=='watch_timer_denied' then
        error_is('permission_denied',watch{on_change=never})
    elseif mode=='watch_reload' then
        mod:on_map_load(function(ctx) bind(ctx.map_generation) end)
        mod:on_map_unload(function() assert(not handle:cancel()) end)
    else
        bind(17)
        if mode=='watch_unload' then
            mod:on_unload(function() assert(not handle:cancel()) end)
        elseif mode=='watch_pause' then
            mod:on_key('117',function() assert(edges=='','watch sampled during pause or caught up on resume') end)
        elseif mode=='watch_fault' or mode=='watch_return' then
            assert(dluma.timer.every_game(0.1,function() ticks=ticks+1 end))
        end
    end
    mod:on_key('119',function()
        local expected={watch_edges='DA',watch_gap='DA',watch_reload='DD',
                        watch_pause='D',watch_cancel='D',watch_fault='D',watch_return='D'}
        assert(edges==(expected[mode] or ''),mode..' edges: '..edges)
        local failing={watch_fault=true,watch_return=true,watch_terminal=true,watch_denied=true}
        assert(errors==(failing[mode] and 1 or 0))
        if mode=='watch_fault' or mode=='watch_return' then assert(ticks==4) end
        dluma.log('info','fixture-ok')
    end)
    return mod
end

if mode:sub(1,7)=='health_' then
    local watch=dluma.std.watch_player_health_loss
    assert(type(watch)=='function','missing watch_player_health_loss helper')
    local losses,errors,ticks={},0,0
    local handle
    local function expect_error(code,value,problem)
        assert(value==nil and problem and problem.code==code,
            'expected '..code..', got '..tostring(problem and problem.code))
    end
    local function never() error('unexpected health loss') end
    local function bind(generation)
        local threshold
        if mode~='health_default' then threshold=5 end
        handle=assert(watch{
            interval=0.1,threshold=threshold,
            on_loss=function(before,after,amount)
                assert(before.map_generation==generation and after.map_generation==generation)
                assert(before.alive and after.alive and before.max_health==after.max_health)
                assert(amount==before.health-after.health and amount>0)
                losses[#losses+1]=string.format('%.1f>%.1f',before.health,after.health)
                if mode=='health_cancel' then
                    assert(handle:cancel() and not handle:cancel() and not handle:rebaseline())
                elseif mode=='health_fault' then
                    error('fixture loss fault')
                elseif mode=='health_return' then
                    return nil,{code='loss_rejected'}
                end
                before.health=-9; after.health=-8; after.alive=false
            end,
            on_error=function(problem)
                assert(not handle:cancel() and not handle:rebaseline())
                local expected={
                    health_fault='player_health_loss_callback_failed',health_return='loss_rejected',
                    health_terminal='script_owner_inactive',health_denied='permission_denied',
                }
                assert(problem.code==expected[mode],problem.code)
                if mode=='health_fault' then assert(problem.message:find('fixture loss fault',1,true)) end
                errors=errors+1
            end,
        })
    end
    if mode=='health_invalid' then
        for _,opts in ipairs({
            false,{}, {on_loss=false}, {on_loss=never,on_error=false}, {on_loss=never,interval=0.09},
            {on_loss=never,interval=5.01}, {on_loss=never,interval=0/0},
            {on_loss=never,threshold=-1}, {on_loss=never,threshold=1/0},
            {on_loss=never,threshold='5'}, {on_loss=never,unknown=true},
        }) do expect_error('invalid_player_health_loss_watch',watch(opts)) end
    elseif mode=='health_timer_denied' then
        expect_error('permission_denied',watch{on_loss=never})
    elseif mode=='health_scope' then
        expect_error('scope_denied',watch{on_loss=never})
    elseif mode=='health_reload' then
        mod:on_map_load(function(ctx)
            if handle then
                -- Leave the old handle untouched until the exact same map and
                -- numeric generation are active again to exercise its lifetime.
                assert(not handle:rebaseline() and not handle:cancel())
            end
            bind(ctx.map_generation)
        end)
    else
        bind(17)
        if mode=='health_unload' then
            mod:on_unload(function() assert(not handle:rebaseline() and not handle:cancel()) end)
        elseif mode=='health_pause' then
            mod:on_key('117',function() assert(#losses==0,'watch caught up on resume') end)
        elseif mode=='health_reset' then
            mod:on_key('117',function() assert(handle:rebaseline()) end)
        elseif mode=='health_fault' or mode=='health_return' then
            assert(dluma.timer.every_game(0.1,function() ticks=ticks+1 end))
        end
    end
    mod:on_key('119',function()
        local expected={
            health_edges='72.5>67.5,70.0>63.0,63.0>56.0',health_default='75.5>75.0',
            health_rebaseline='40.0>35.0',health_reset='50.0>45.0',
            health_reload='75.5>70.0,60.0>55.0',health_pause='75.5>70.0',
            health_cancel='75.5>70.0',health_fault='75.5>70.0',health_return='75.5>70.0',
        }
        assert(table.concat(losses,',')==(expected[mode] or ''),mode..' losses: '..table.concat(losses,','))
        local failing={health_fault=true,health_return=true,health_terminal=true,health_denied=true}
        assert(errors==(failing[mode] and 1 or 0))
        if mode=='health_fault' or mode=='health_return' then assert(ticks==4) end
        dluma.log('info','fixture-ok')
    end)
    return mod
end

local function read_error(code, retryable)
    local result, err = dluma.player.vitals()
    assert(result == nil and err and err.code == code and err.retryable == retryable)
    assert(err.capability == 'player.vitals' and err.permission == 'player.read')
end
if mode == 'denied' then
    read_error('permission_denied', false)
elseif mode == 'legacy' then
    read_error('host_adapter_unavailable', true)
elseif mode == 'unsupported' then
    read_error('unsupported_capability', true)
elseif mode == 'editor' then
    read_error('unsupported_capability', false)
elseif mode == 'no_map' then
    read_error('not_ready', true)
elseif mode == 'stale' or mode == 'stale_owner_map' then
    read_error('stale_map_generation', true)
elseif mode == 'retired' then
    read_error('script_owner_inactive', false)
elseif mode == 'invalid_bool' or mode == 'invalid_health' or mode == 'invalid_max' or mode == 'invalid_size' then
    read_error('invalid_host_result', false)
else
    local row, err = dluma.player.vitals()
    assert(row and err == nil and row.max_health == 140 and row.map_generation == 17)
    if mode == 'alive' then
        assert(row.health == 75.5 and row.alive == true)
    elseif mode == 'acting_dead' then
        assert(row.health == 10 and row.alive == false)
    elseif mode == 'zero' then
        assert(row.health == 0 and row.alive == false)
    else
        error('unexpected mode')
    end
end
return mod
