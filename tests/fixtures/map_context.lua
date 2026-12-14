local mod = dluma.mod()
local current, is_current = dluma.map.current, dluma.map.is_current
local mode = dluma.current_project()
local function err_is(code, retryable, result, err)
    assert(result == nil and err and err.code == code and err.retryable == retryable,
        'expected ' .. code .. ', got ' .. tostring(err and err.code))
end
local function inactive()
    err_is('not_ready', true, current())
    assert(is_current(17) == false)
end
if mode == 'editor' then
    err_is('unsupported_context', false, current())
    err_is('unsupported_context', false, is_current(17))
elseif mode == 'ownerless' then
    err_is('script_owner_inactive', false, current())
    err_is('script_owner_inactive', false, is_current(17))
elseif mode == 'frontend' or mode == 'zero-generation' then
    inactive()
elseif mode == '' or mode == nil then
    local snap = assert(current())
    assert(snap.project == '' and snap.map == 'DemoMap' and snap.map_generation == 17)
    assert(is_current(snap) and is_current(17))
else
    local first = assert(current())
    assert(first.project == mode and first.map == 'DemoMap' and first.map_generation == 17)
    assert(is_current(first) and is_current(17))
    assert(is_current(16) == false)
    assert(is_current({map='OtherMap', project=mode, map_generation=17}) == false)
    assert(is_current({map='DemoMap', project='OtherProject', map_generation=17}) == false)
    first.map = 'mutated copy'
    assert(is_current(first) == false)
    first = assert(current())
    assert(first.map == 'DemoMap')
    if mode == 'invalid' then
        for _, invalid in ipairs({
            0, -1, 17.0, math.huge, 4294967296, '17', {}, false,
            {map='DemoMap', project=mode},
            {map='DemoMap\0', project=mode, map_generation=17},
            {map='DemoMap', project=string.rep('x',256), map_generation=17},
        }) do
            err_is('invalid_argument', false, is_current(invalid))
        end
        err_is('invalid_argument', false, is_current())
        err_is('invalid_argument', false, is_current(17, 17))
    elseif mode == 'lifecycle' then
        local phase = 0
        mod:on_map_load(function(ctx)
            local now = assert(current())
            assert(now.map == first.map and now.project == first.project)
            assert(now.map_generation == ctx.map_generation and is_current(now))
            if phase == 0 then
                assert(now.map_generation == 17 and is_current(first))
                phase = 1
            else
                assert(phase == 3 and now.map_generation == 18)
                assert(is_current(first) == false and is_current(17) == false and is_current(18))
                phase = 4
            end
        end)
        mod:on_map_unload(function()
            assert(phase == 1 and dluma.current_map() == 'DemoMap')
            inactive()
            assert(is_current(first) == false)
            phase = 2
        end)
        mod:on_update(function()
            assert(phase == 2)
            inactive()
            phase = 3
        end)
        mod:on_unload(function()
            assert(phase == 4)
            err_is('not_ready', true, current())
            assert(is_current(18) == false)
            dluma.log('info', 'fixture-ok')
        end)
    end
end
return mod
