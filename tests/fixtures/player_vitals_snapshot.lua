local mod = dluma.mod()
local mode = dluma.current_project()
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
