local mod=dluma.mod()
local bind=dluma.std.bind_options
local mode=dluma.current_project()
local binding, changes, errors, legacy = nil, 0, 0, 0
local function code(expected,value,err)
    assert(value==nil and err and err.code==expected,
        'expected '..expected..', got '..tostring(err and err.code))
end
local function unexpected() error('unexpected change') end
mod:on_update(function()
    if mode=='live' then
        local saved=binding:snapshot()
        assert(changes==2 and not saved.effects and saved.speed==5 and saved.label=='')
    elseif mode=='failure' then
        assert(changes==1 and errors==1 and binding:snapshot().speed==7)
    elseif mode=='cancel' then
        assert(changes==1 and binding:snapshot().speed==5 and not binding:cancel())
    elseif mode=='legacy' then
        assert(legacy==1)
    end
    dluma.log('info','fixture-ok')
end)

if mode=='live' then
    binding=assert(bind({'effects','speed','label'},function(ctx,values,change)
        changes=changes+1
        assert(ctx.scope=='global')
        if changes==1 then
            assert(change.key=='speed' and change.old_value==0 and change.value==5)
            assert(values.speed==5 and values.effects==true and values.label=='')
        else
            assert(change.key=='effects' and change.old_value==true and change.value==false)
            assert(values.speed==5 and values.effects==false and values.label=='')
        end
        values.label='not an edit'; change.value=-1
    end))
    local initial=binding:snapshot()
    assert(initial.effects==true and initial.speed==0 and initial.label=='')
    assert(changes==0)
    initial.speed=-1
    assert(binding:snapshot().speed==0)
elseif mode=='failure' then
    binding=assert(bind({'speed'},function(_,values,change)
        changes=changes+1
        assert(change.old_value==0 and change.value==7 and values.speed==7)
    end,function(ctx,problem)
        assert(ctx.scope=='global' and problem.code=='config_read_failed' and problem.retryable==true)
        assert(binding:snapshot().speed==0)
        errors=errors+1
    end))
elseif mode=='cancel' then
    binding=assert(bind({'speed'},function()
        changes=changes+1
        assert(binding:cancel() and not binding:cancel())
        local direct=assert(mod:on_config_changed(unexpected),'cancel must free the callback slot')
        assert(mod:off(direct))
    end))
elseif mode=='invalid' then
    for _,keys in ipairs({{},{[2]='speed'},{'speed',extra='label'},
        {'speed','speed'},{'bad\0key'},{'bad.'},{string.rep('a',65)},{12}}) do
        code('invalid_config_binding',bind(keys,unexpected))
    end
    local many={}; for i=1,17 do many[i]='key'..i end
    code('invalid_config_binding',bind(many,unexpected))
    code('invalid_config_binding',bind({'speed'},false))
    code('invalid_config_binding',bind({'speed'},unexpected,false))
elseif mode=='scope' then
    code('config_live_scope_unsupported',bind({'speed'},unexpected))
elseif mode=='initial_failure' then
    code('config_key_unknown',bind({'speed','absent','label'},unexpected))
elseif mode=='callback_limit' then
    code('callback_limit',bind({'speed'},unexpected))
elseif mode=='legacy' then
    assert(dluma.configuration.get('effects')==true)
    assert(mod:on_config_changed(function(_,change)
        assert(change.key=='speed' and change.old_value==0 and change.value==2)
        legacy=legacy+1
    end))
else
    error('unexpected fixture mode '..mode)
end
return mod
