local mod=dluma.mod()
local mode=dluma.current_project()
local describe=dluma.configuration.describe
assert(type(describe)=='function','configuration description API missing')
local function expect(code,...)
    local value,err=describe(...)
    assert(value==nil and err.code==code,'expected '..code..', got '..tostring(err and err.code))
    return err
end
local current
if mode=='refresh' then
    current=assert(describe('enabled'))
    assert(current.value==false)
    mod:on_config_changed(function(ctx,change)
        assert(change.key=='enabled' and change.value==true)
        local replacement=assert(describe(change.key))
        assert(replacement.value==true and current.value==false)
        current=replacement
    end)
end
mod:on_key('119',function()
    if mode=='boolean' or mode=='saved_same' then
        local opt=assert(describe('enabled'))
        assert(opt.key=='enabled' and opt.type=='boolean' and opt.label=='Show overlay')
        assert(opt.description=='' and opt.default==false and opt.value==false)
        assert(opt.has_saved_override==(mode=='saved_same'))
        assert(opt.options==nil and opt.minimum==nil)
        assert(dluma.configuration.get('enabled')==opt.value)
        opt.value=true
        assert(assert(describe('enabled')).value==false)
    elseif mode=='integer' then
        local opt=assert(describe('level'))
        assert(opt.type=='integer' and opt.label=='Intensity' and opt.description=='Overlay intensity')
        assert(opt.default==-50 and opt.value==0 and opt.has_saved_override)
        assert(opt.minimum==-50 and opt.maximum==100 and opt.step==5)
        assert(opt.options==nil and opt.max_length==nil)
    elseif mode=='keybind' then
        local opt=assert(describe('shortcut'))
        assert(opt.type=='keybind' and opt.default==119 and opt.value==120)
        assert(opt.minimum==1 and opt.maximum==254 and opt.step==1)
    elseif mode=='text' then
        local opt=assert(describe('notes'))
        assert(opt.type=='text' and opt.default=='' and opt.value=='' and opt.max_length==12)
        assert(not opt.has_saved_override and opt.options==nil and opt.minimum==nil)
    elseif mode=='multibyte' then
        local opt=assert(describe('notes'))
        assert(opt.value=='é☺' and #opt.value==5 and opt.max_length==2)
        assert(opt.has_saved_override and opt.default=='')
    elseif mode=='enum' then
        local opt=assert(describe('choice'))
        assert(opt.type=='enum' and opt.default=='steady' and opt.value=='fast' and opt.has_saved_override)
        assert(#opt.options==2 and opt.options[1].value=='steady' and opt.options[2].label=='Vélocité')
        opt.options[2].label='edited'
        assert(assert(describe('choice')).options[2].label=='Vélocité')
    elseif mode=='refresh' then
        assert(current and current.value==true and current.default==false)
    elseif mode=='unknown' then
        expect('config_key_unknown','does_not_exist')
    elseif mode=='denied' then
        assert(expect('permission_denied','enabled').permission=='configuration.read')
    elseif mode=='read_error' then
        expect('config_value_invalid','enabled')
    elseif mode=='schema_stale' then
        expect('config_schema_stale','enabled')
    elseif mode=='invalid' then
        for _,bad in ipairs({'',false,1,'a\0b','a b','hello.',string.rep('a',65)}) do
            expect('config_key_invalid',bad)
        end
    elseif mode=='legacy' or mode=='index_only' or mode=='short_host' or mode=='no_adapter' then
        expect('host_adapter_unavailable','enabled')
        assert(dluma.configuration.get('enabled')==false)
        if mode=='index_only' or mode=='short_host' then
            assert(#assert(dluma.world.list_indexed('Object')).items==0)
        end
    else
        local keys={bad_integer='bad_integer',bad_enum='choice',overflow='choice',
                    duplicate_enum='choice',long_text='notes'}
        expect('invalid_host_result',keys[mode] or 'enabled')
    end
    dluma.log('info','fixture-ok')
end)
return mod
