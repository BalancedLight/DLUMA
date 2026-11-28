local mod=dluma.mod()
local mode=dluma.current_project()
local timeline=dluma.xui.timeline
local path='/Panel/Slot'
assert(type(timeline)=='function','one-resolve XUI timeline API missing')
local function expect(code,screen,selector)
    local sample,err=timeline(screen,selector)
    assert(sample==nil and err.code==code,'expected '..code..', got '..tostring(err and err.code))
    return err
end
local old
if mode=='reload' then
    old=assert(timeline('HUD.xui',path))
    assert(old.map_generation==17 and old.playing==true and old.time==12.5)
end
mod:on_key('119',function()
    if mode=='running' or mode=='stopped' or mode=='default_screen' or mode=='reload' then
        local screen
        if mode~='default_screen' then screen='HUD.xui' end
        local sample=assert(timeline(screen,path))
        local playing=mode~='stopped' and mode~='reload'
        assert(sample.playing==playing and sample.time==(playing and 12.5 or 0))
        assert(sample.speed==0.5)
        assert(sample.map_generation==(mode=='reload' and 18 or 17))
        if old then assert(old.playing==true and old.map_generation==17 and old.time==12.5) end
    elseif mode=='blocked' then
        assert(expect('permission_denied','HUD.xui',path).permission=='ui.overlay')
    elseif mode=='unavailable' or mode=='legacy' or mode=='previous_host' then
        expect('host_adapter_unavailable','HUD.xui',path)
        if mode=='previous_host' then
            assert(assert(dluma.configuration.describe('still_supported')).value==false)
        end
    elseif mode=='invalid' then
        for _,value in ipairs({'Slot','/','//Panel','/Panel/','/Panel//Slot','/Panel/Sl\0ot',
                               '/Panel/Child:slot','/Panel\\Slot',string.rep('/',384),false,1}) do
            expect('invalid_argument','HUD.xui',value)
        end
        for _,screen in ipairs({'data/menu/HUD.xui','HUD\0.xui','HUD:alternate',false,1}) do
            expect('invalid_argument',screen,path)
        end
    elseif mode=='not_found' then
        expect('not_found','HUD.xui','/Panel/Missing')
    elseif mode=='ambiguous' then
        assert(not expect('invalid_argument','HUD.xui',path).retryable)
    elseif mode=='not_ready' or mode=='no_map' then
        assert(expect('not_ready','HUD.xui',path).retryable)
    elseif mode=='stale' then
        assert(expect('stale_map_generation','HUD.xui',path).retryable)
    else
        expect('invalid_host_result','HUD.xui',path)
    end
    dluma.log('info','fixture-ok')
end)
return mod
