local mod=dluma.mod()
local mode=dluma.current_project()
local status=dluma.audio.music.sensor_status
assert(type(status)=='function')
local function expect(code)
    local sample,e=status()
    assert(sample==nil and e.code==code,'expected '..code..', got '..tostring(e and e.code))
    return e
end
local previous
if mode=='reload' then
    previous=assert(status())
    assert(previous.map_generation==17)
end
mod:on_key('119',function()
    if mode=='blocked' then
        assert(expect('permission_denied').permission=='audio.play')
    elseif mode=='global' or mode=='editor' then
        expect('scope_denied')
    elseif mode=='unavailable' or mode=='legacy' or mode=='previous_host' then
        expect('host_adapter_unavailable')
        if mode=='previous_host' then
            assert(assert(dluma.xui.timeline('HUD.xui','/Panel')).time==5.0)
        end
    elseif mode=='not_ready' or mode=='no_map' then
        assert(expect('not_ready').retryable)
    elseif mode=='stale' then
        assert(expect('stale_map_generation').retryable)
    elseif mode:sub(1,4)=='bad_' then
        expect('invalid_host_result')
    else
        local reasons={active='active',stock='waiting_for_stock',api='api_music_owned',
                       pending='selector_pending',main='main_cue_unavailable',
                       ambient='waiting_for_ambient_hold',reload='active'}
        local sample=assert(status())
        assert(sample.reason==reasons[mode] and sample.selected_preset=='Encounter')
        assert(sample.map_generation==(mode=='reload' and 18 or 17))
        if previous then assert(previous.map_generation==17) end
        if mode=='main' then
            assert(sample.main_probe_attempts==3 and sample.phase==0 and sample.playback==0
                   and sample.cue==nil and sample.sequence_preset==nil)
        else
            assert(sample.phase==2 and sample.playback==3 and sample.cue=='loop'
                   and sample.sequence_preset=='Previous' and sample.main_probe_attempts==0)
        end
    end
    dluma.log('info','fixture-ok')
end)
return mod
