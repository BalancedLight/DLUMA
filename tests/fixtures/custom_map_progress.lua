local mod = dluma.mod()
local p = dluma.std
local mode = dluma.current_map()
local function code(expected, value, err)
    assert(value == nil and err and err.code == expected,
        'expected ' .. expected .. ', got ' .. tostring(err and err.code))
end
local function missing(slot)
    local value, err = p.progress_load(slot)
    assert(value == nil and err == nil)
end
local function record()
    return {version=3, checkpoint='Courtyard: arrivée', data='{"ready":true}\nline:2'}
end
if mode:match('^resume_') then
    local pick = p.progress_resume_choice
    assert(type(pick) == 'function', 'missing progress resume selection API')
    local order = {'Entry', 'Camp', 'Roof', 'Final'}
    local function absent(value, err)
        assert(value == nil and err == nil)
    end
    if mode == 'resume_empty' then
        absent(pick(1, order))
    elseif mode == 'resume_rank' then
        local choice = assert(pick(1, order))
        assert(choice.id == 'a-roof' and choice.version == 1 and choice.checkpoint == 'Roof' and choice.rank == 3)
        for key in pairs(choice) do assert(key == 'id' or key == 'version' or key == 'checkpoint' or key == 'rank') end
        choice.id, choice.checkpoint, choice.rank = 'changed', 'changed', -1
        local different_order = assert(pick(1, {'Roof', 'Entry', 'Camp'}))
        assert(different_order.id == 'z-middle' and different_order.checkpoint == 'Camp' and different_order.rank == 3)
    elseif mode == 'resume_no_match' then
        absent(pick(1, {'Final'}))  -- Known name but incompatible schema version.
        absent(pick(3, order))
    elseif mode == 'resume_limit' then
        local order_max = {}
        for i=1,63 do order_max[i] = 'Chapter-' .. i end
        order_max[64] = 'Roof'
        assert(assert(pick(1, order_max)).rank == 64)
    elseif mode == 'resume_invalid' then
        for _, version in ipairs({0, -1, math.huge, 1.5, 2147483648, false, '1'}) do
            code('invalid_progress_resume_query', pick(version, order))
        end
        for _, keys in ipairs({
            {}, { [2]='Roof' }, { [65]='Roof' }, { [1.5]='Roof' }, {Roof=true},
            {'Roof', 'Roof'}, {'Roof', false}, {''}, {'a\nb'}, {'a\0b'},
            {string.char(255)}, {string.rep('a',65)}, 'Roof', false
        }) do
            code('invalid_progress_resume_query', pick(1, keys))
        end
        code('invalid_progress_resume_query', pick(1, nil))
    elseif mode == 'resume_other_owner' then
        local choice = assert(pick(1, order))
        assert(choice.id == 'a-roof' and choice.checkpoint == 'Camp' and choice.rank == 2)
    elseif mode == 'resume_noproject' then
        local value, err = pick(1, order)
        assert(value == nil and err and err.code == 'progress_project_unavailable' and err.retryable)
    else
        local expected = {
            resume_denied='permission_denied', resume_unsupported='unsupported_capability',
            resume_global='progress_scope_not_supported', resume_readfail='storage_read_failed',
            resume_corrupt='progress_corrupt', resume_format='progress_format_unsupported',
        }
        assert(expected[mode])
        code(expected[mode], pick(1, order))
    end
elseif mode == 'summary_empty' then
    local rows, err = p.progress_summaries()
    assert(type(rows) == 'table' and next(rows) == nil and err == nil)
elseif mode == 'summary_sorted' then
    local rows, err = p.progress_summaries()
    assert(rows and #rows == 2 and err == nil)
    assert(rows[1].id == 'slot-a' and rows[1].version == 12 and rows[1].checkpoint == 'Gate')
    assert(rows[2].id == 'slot-z' and rows[2].version == 3 and rows[2].checkpoint == 'Roof')
    for _, row in ipairs(rows) do
        for key in pairs(row) do assert(key == 'id' or key == 'version' or key == 'checkpoint') end
    end
    rows[1].id, rows[1].version, rows[1].checkpoint = 'changed', 99, 'Nowhere'
    rows[2] = nil
    local fresh = assert(p.progress_summaries())
    assert(#fresh == 2 and fresh[1].id == 'slot-a' and fresh[1].version == 12 and fresh[1].checkpoint == 'Gate')
    assert(fresh[2].id == 'slot-z')
elseif mode == 'summary_owner' then
    local rows = assert(p.progress_summaries())
    assert(#rows == 1 and rows[1].id == 'slot-a' and rows[1].version == 7 and rows[1].checkpoint == 'Tunnel')
elseif mode == 'summary_corrupt' then
    code('progress_corrupt', p.progress_summaries())
elseif mode == 'summary_format' then
    code('progress_format_unsupported', p.progress_summaries())
elseif mode == 'summary_readfail' then
    code('storage_read_failed', p.progress_summaries())
elseif mode == 'summary_denied' then
    code('permission_denied', p.progress_summaries())
elseif mode == 'summary_unsupported' then
    code('unsupported_capability', p.progress_summaries())
elseif mode == 'summary_global' then
    code('progress_scope_not_supported', p.progress_summaries())
elseif mode == 'summary_noproject' then
    local rows, err = p.progress_summaries()
    assert(rows == nil and err and err.code == 'progress_project_unavailable' and err.retryable)
elseif mode == 'write' then
    assert(#assert(p.progress_list()) == 0)
    missing('first')
    assert(p.progress_reset('first'))
    assert(p.progress_save('z-last', {version=1, checkpoint='Outro'}))
    assert(p.progress_save('first', record()))
    assert(table.concat(assert(p.progress_list()), ',') == 'first,z-last')
    local old = assert(p.progress_load('first'))
    old.version, old.data = 99, 'not saved'
    local again = assert(p.progress_load('first'))
    assert(again.version == 3 and again.checkpoint == record().checkpoint and again.data == record().data)
    assert(p.progress_load('z-last').data == '')
elseif mode == 'read' then
    local actual = assert(p.progress_load('first'))
    assert(actual.version == 3 and actual.checkpoint == record().checkpoint and actual.data == record().data)
    assert(type(p.progress_reset_if_unchanged) == 'function', 'guarded slot reset missing')
    local stale = assert(p.progress_load('first'))
    assert(p.progress_save('first', {version=4, checkpoint='After the bridge'}))
    code('progress_slot_changed', p.progress_reset_if_unchanged('first', stale))
    local current = assert(p.progress_load('first'))
    code('progress_slot_changed', p.progress_reset_if_unchanged('first',
        {version=current.version, checkpoint=current.checkpoint, data='different'}))
    code('invalid_progress_record', p.progress_reset_if_unchanged('first', nil))
    assert(p.progress_load('first').version == 4)
    assert(p.progress_reset('z-last'))
    assert(p.progress_reset('z-last'))
    assert(table.concat(assert(p.progress_list()), ',') == 'first')
    assert(p.progress_load('first').version == 4)
    assert(p.progress_reset_if_unchanged('first',current))
    code('progress_slot_changed', p.progress_reset_if_unchanged('first',current))
    missing('first')
    assert(#assert(p.progress_list()) == 0)
elseif mode == 'isolated' then
    assert(#assert(p.progress_list()) == 0)
    missing('first')
    assert(p.progress_save('first', {version=7, checkpoint='Separate script'}))
    assert(p.progress_load('first').version == 7)
elseif mode == 'invalid' then
    code('invalid_progress_slot', p.progress_load('../escaped'))
    code('invalid_progress_slot', p.progress_save('A', record()))
    code('invalid_progress_slot', p.progress_reset('a\0b'))
    code('invalid_progress_slot', p.progress_load(string.rep('a', 33)))
    for _, row in ipairs({
        {version=0,checkpoint='Here'}, {version=1.5,checkpoint='Here'},
        {version=math.huge,checkpoint='Here'}, {version=1,checkpoint=''},
        {version=1,checkpoint='Line\nbreak'}, {version=1,checkpoint='Here',data=false},
        {version=1,checkpoint='Here',data='a\0b'}, {version=1,checkpoint='Here',data=string.char(255)},
        {version=1,checkpoint='Here',data=string.rep('x',1025)}, {version=1,checkpoint='Here',phase=2}
    }) do code('invalid_progress_record', p.progress_save('a', row)) end
elseif mode == 'limit' then
    local maximum = {version=2147483647,checkpoint=string.rep('a',64),data=string.rep('x',1024)}
    for i=1,8 do assert(p.progress_save('extra'..i, maximum)) end
    assert(#assert(p.progress_list()) == 8)
    assert(p.progress_load('extra8').data == maximum.data)
    code('progress_slot_limit', p.progress_save('extra9', record()))
elseif mode == 'limit_after_reload' then
    assert(p.progress_save('extra8', record()))
    assert(p.progress_reset('extra6'))
    assert(p.progress_save('extra9', record()))
    assert(#assert(p.progress_list()) == 8)
    local summaries = assert(p.progress_summaries())
    assert(#summaries == 8 and summaries[1].id == 'extra1' and summaries[1].version == 2147483647)
    assert(#summaries[1].checkpoint == 64 and summaries[8].id == 'extra9')
elseif mode == 'blocked' then
    code('permission_denied', p.progress_list())
    code('permission_denied', p.progress_load('first'))
    code('permission_denied', p.progress_save('first', record()))
    code('permission_denied', p.progress_reset('first'))
elseif mode == 'unsupported' then
    code('unsupported_capability', p.progress_list())
    code('unsupported_capability', p.progress_save('first', record()))
elseif mode == 'global' then
    code('progress_scope_not_supported', p.progress_list())
elseif mode == 'noproject' then
    local value, err = p.progress_list()
    assert(value == nil and err.code == 'progress_project_unavailable' and err.retryable)
elseif mode == 'readfail' then
    code('storage_read_failed', p.progress_load('first'))
    code('storage_read_failed', p.progress_save('first', record()))
    code('storage_read_failed', p.progress_reset('first'))
elseif mode == 'writefail' then
    local old = assert(p.progress_load('first')).checkpoint
    code('progress_write_failed', p.progress_save('first', record()))
    code('progress_write_failed', p.progress_reset('first'))
    assert(assert(p.progress_load('first')).checkpoint == old)
elseif mode == 'truncated' or mode == 'duplicate' or mode == 'trailing' or mode == 'format' then
    local expected = mode == 'format' and 'progress_format_unsupported' or 'progress_corrupt'
    code(expected, p.progress_list())
    code(expected, p.progress_load('first'))
    code(expected, p.progress_save('first', record()))
    code(expected, p.progress_reset('first'))
else
    error('unknown fixture mode')
end
return mod
