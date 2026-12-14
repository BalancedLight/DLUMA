local mod = dluma.mod()
local inspect = dluma.xui.inspect
local screen, left, right = 'MyHud.xui', '/Left/Shared/T_Label', '/Right/Shared/T_Label'
local mode = assert(dluma.current_project())
local function want_code(code, value, err)
    assert(value == nil and err and err.code == code,
        'expected ' .. code .. ', got ' .. tostring(err and err.code))
    return err
end
if mode == 'batch' then
    local all = {'visible','opacity','position','color','text',
                 'animation_playing','animation_time','animation_speed'}
    local value = assert(inspect(screen, left, all))
    assert(value.visible == false and value.opacity == 0)
    assert(value.color.r == 0.25 and value.color.g == 0.5 and value.color.b == 0.75 and value.color.a == nil)
    assert(value.position.x == 4 and value.position.y == 2 and value.position.z == 3)
    assert(value.text == '' and value.animation_playing == false
        and value.animation_time == 0 and value.animation_speed == 1)
    local other = assert(inspect(screen, right, {'position','text'}))
    assert(other.position.x == 9 and other.text == '&Right_label&')
    assert(other.opacity == nil)
    value.position.x = 100
    assert(assert(inspect(screen,left,{'position'})).position.x == 4)
elseif mode == 'invalid' then
    for _, path in ipairs({'T_Label','Left/T_Label','/','/Left//T_Label',
                            '/Left/T_Label/','/Left/../T_Label','/Left/T_Label\0extra'}) do
        want_code('invalid_argument', inspect(screen, path, {'visible'}))
    end
    want_code('invalid_argument', inspect('Some/Path.xui', left, {'visible'}))
    want_code('invalid_argument', inspect(false, left, {'visible'}))
    want_code('invalid_argument', inspect(screen, left, {}))
    want_code('invalid_argument', inspect(screen, left, {[2]='visible'}))
    want_code('invalid_argument', inspect(screen, left, {'visible',key='opacity'}))
    want_code('invalid_argument', inspect(screen, left, {'visible','visible'}))
    want_code('invalid_argument', inspect(screen, left, {'visible',{'position'}}))
    want_code('invalid_argument', inspect(screen, left, {'visible','unsupported'}))
    want_code('invalid_argument', inspect(screen, left,
        {'visible','opacity','position','color','text','animation_playing','animation_time','animation_speed','opacity'}))
elseif mode == 'ambiguous' then
    want_code('invalid_argument', inspect(screen, '/Left/Twin', {'visible','opacity'}))
elseif mode == 'blocked' then
    want_code('permission_denied', inspect(screen, left, {'visible','opacity'}))
elseif mode == 'unsupported' then
    want_code('unsupported_capability', inspect(screen, left, {'color'}))
elseif mode == 'missing' then
    want_code('not_found', inspect(screen, '/Missing/T_Label', {'text'}))
elseif mode == 'retired' then
    local err = want_code('xui_document_retired', inspect(screen, left, {'visible','opacity','position'}))
    assert(err.retryable == true and err.message == 'retired during the property read')
elseif mode == 'rebuild' then
    assert(inspect(screen, left, {'position'}).position.x == 4)
    mod:on_map_load(function(ctx)
        assert(ctx.map_generation == 18 and ctx.map == 'SameRoom')
        assert(inspect(screen,left,{'position'}).position.x == 14)
        dluma.log('info','xui-rebuild-ok')
    end)
elseif mode == 'compatible' then
    local node = assert(dluma.xui.element(screen, 'T_Label'))
    assert(node:get('visible') == false)
    assert(assert(dluma.xui.element(screen, 'screen'):child('Left'):child('Shared'):child('T_Label')):get('text') == '')
    assert(inspect(nil, '/Panel', {'visible'}).visible == false)
    assert(inspect(screen, '/screen', {'visible'}).visible == false)
else
    error('unknown fixture mode ' .. mode)
end
return mod
