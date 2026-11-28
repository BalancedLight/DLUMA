local mod = dluma.mod()
local closest = dluma.world.nearest_tracked_class
local p = {x=0, y=0, z=0}
local cls = 'HumanAI'
local mode = assert(dluma.current_project())
local function expect_code(code, value, err)
    assert(value == nil and err and err.code == code,
        'expected ' .. code .. ', got ' .. tostring(err and err.code))
end
local function missing(value, err)
    assert(value == nil and err == nil)
end
local function find(name)
    return assert(dluma.world.find(name))
end
if mode == 'blocked' then
    expect_code('permission_denied', closest({}, p, cls, 4))
elseif mode == 'unsupported' then
    expect_code('unsupported_capability', closest({}, p, cls, 4))
elseif mode == 'not_ready' then
    expect_code('map_not_ready', closest({}, p, cls, 4))
else
    local near, far, decoy, tie = find('near'), find('far'), find('decoy'), find('tie')
    if mode == 'selection' then
        local result = assert(closest({decoy,far,tie,near}, p, cls, 5))
        assert(result.name == 'near' and result.class_name == cls and result.id == 1)
        assert(result.distance == 3 and result.position.x == 3 and result.position.y == 0
            and result.position.z == 0 and result.map_generation == 17)
        assert(closest({tie,near}, p, cls, 3).name == 'near') -- smaller object ID wins the exact tie
        assert(closest({near}, {x=3,y=0,z=0}, cls, 0).distance == 0)
        result.position.x = 88
        assert(closest({near}, p, cls, 3).position.x == 3)
        missing(closest({near}, p, 'humanai', 5))
        missing(closest({near}, p, cls, 2))
        missing(closest({decoy}, p, cls, 1000))
        missing(closest({}, p, cls, 0))
    elseif mode == 'invalid' then
        expect_code('invalid_tracked_query', closest({}, p, 'HumanAI\0garbage', 5))
        expect_code('invalid_tracked_query', closest({}, p, cls, 0/0))
        expect_code('invalid_tracked_query', closest({}, p, cls, -1))
        expect_code('invalid_tracked_query', closest({}, {x='0',y=0,z=0}, cls, 5))
        expect_code('invalid_tracked_query', closest({}, {x=math.huge,y=0,z=0}, cls, 5))
        expect_code('invalid_tracked_candidates', closest({[2]=near}, p, cls, 4))
        expect_code('invalid_tracked_candidates', closest({near,tag=far}, p, cls, 4))
        expect_code('invalid_tracked_candidates', closest({near,{}}, p, cls, 4))
        local many = {}; for i=1,17 do many[i] = near end
        expect_code('invalid_tracked_candidates', closest(many, p, cls, 4))
    elseif mode == 'unreadable' then
        expect_code('world_position_unavailable', closest({near,far}, p, cls, 4))
    elseif mode == 'invalid_position' then
        expect_code('invalid_world_position', closest({near}, p, cls, 4))
    elseif mode == 'changed_identity' or mode == 'reused_id' then
        expect_code('stale_object_handle', closest({near}, p, cls, 4))
    elseif mode == 'retired_during_read' then
        expect_code('stale_object_handle', closest({near}, p, cls, 4))
    elseif mode == 'reload' then
        assert(closest({near}, p, cls, 4).map_generation == 17)
        mod:on_map_load(function(ctx)
            assert(ctx.map_generation == 18 and ctx.map == 'SameRoom')
            expect_code('stale_object_handle', closest({near}, p, cls, 4))
            local fresh = find('near')
            assert(closest({fresh}, p, cls, 4).map_generation == 18)
            dluma.log('info', 'reload-fixture-ok')
        end)
    else
        error('unknown fixture mode ' .. mode)
    end
end
return mod
