local mod=dluma.mod()
local watch=dluma.std.watch_marker_range
assert(type(watch)=='function','missing watch_marker_range helper')
local mode=dluma.current_project()
local sequence
local changes,calls='',0
local function opts()
    return {
        name='Bridge', expected_class='ModelObject', interval=0.1,
        enter_radius=4, exit_radius=5,
        enter_vertical_tolerance=1, exit_vertical_tolerance=2,
        on_enter=function(ctx,name)
            assert(ctx.map=='DemoMap' and name=='Bridge')
            changes=changes..'E'
            dluma.log('info','fixture-enter')
            if mode=='cancel' then assert(sequence:cancel() and not sequence:cancel()) end
            if mode=='callback_error' then error('fixture edge failure') end
        end,
        on_exit=function(ctx,name)
            assert(ctx.map=='DemoMap' and name=='Bridge')
            changes=changes..'X'
            dluma.log('info','fixture-exit')
        end,
        on_error=function(ctx,problem)
            assert(ctx.map_generation==17 and not sequence:cancel())
            local code=mode=='callback_error' and 'marker_range_callback_failed' or 'wrong_object_class'
            assert(problem.code==code, 'unexpected error '..tostring(problem.code))
            calls=calls+1
            dluma.log('info','fixture-reported')
        end,
    }
end
local function error_is(code,value,problem)
    assert(value==nil and problem and problem.code==code,
        'expected '..code..', got '..tostring(problem and problem.code))
end
if mode=='invalid' then
    for _,edit in ipairs({
        function(o) o.name='Bridge\0' end,
        function(o) o.exit_radius=o.enter_radius-1 end,
        function(o) o.exit_vertical_tolerance=o.enter_vertical_tolerance-1 end,
        function(o) o.enter_vertical_tolerance=math.huge end,
        function(o) o.interval=0/0 end,
        function(o) o.interval=0.099 end,
        function(o) o.interval=5.1 end,
        function(o) o.expected_class='' end,
        function(o) o.on_exit, o.on_enter=nil,nil end,
        function(o) o.on_error=false end,
        function(o) o.unknown=1 end,
    }) do
        local o=opts(); edit(o); error_is('invalid_marker_range_watch',watch(o))
    end
elseif mode=='unsupported' then
    error_is('unsupported_capability',watch(opts()))
elseif mode=='denied' then
    error_is('permission_denied',watch(opts()))
elseif mode=='reload' then
    local first=assert(dluma.map.current())
    mod:on_map_load(function(ctx)
        if ctx.map_generation==18 then
            assert(not sequence:cancel() and dluma.map.is_current(first)==false)
        end
        sequence=assert(watch(opts()))
    end)
    mod:on_map_unload(function()
        assert(not sequence:cancel(), 'map timer should retire before unload callbacks')
        error_is('not_ready',dluma.map.current())
    end)
else
    if mode=='cancel' then
        local old=assert(watch(opts()))
        assert(old:cancel() and not old:cancel())
    end
    local settings=opts()
    if mode=='exit_only' then settings.on_enter=nil; settings.interval=nil end
    if mode=='terminal_log' then settings.on_error=nil end
    sequence=assert(watch(settings))
    if mode=='edges' then
        settings.enter_radius=0
        settings.on_enter=function() error('options must be captured') end
    end
    if mode=='terminal' or mode=='callback_error' then
        assert(dluma.timer.every_game(0.1,function() dluma.log('info','fixture-unrelated') end))
    end
    if mode=='script_unload' then
        mod:on_unload(function() assert(not sequence:cancel()) end)
    end
end
mod:on_key('119',function()
    local want={edges='EXEX',recover='EXE',pause='E',reload='EE',cancel='E',
                terminal='',callback_error='E',script_unload='E',exit_only='X'}
    assert(changes==(want[mode] or ''), mode..': events were '..changes)
    assert(calls==((mode=='terminal' or mode=='callback_error') and 1 or 0))
    dluma.log('info','fixture-ok')
end)
return mod
