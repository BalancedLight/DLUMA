local mod = dluma.mod()
local capture = dluma.std.anchor_frame
local mode = dluma.current_project()
local function want_code(code, value, err)
    assert(value == nil and err and err.code == code,
           'expected ' .. code .. ', got ' .. tostring(err and err.code))
    return err
end
local function near(a,b) return math.abs(a-b)<0.00001 end
local function world(x,y,z) return {x=x,y=y,z=z} end
local function local_(forward,lateral,up) return {forward=forward,lateral=lateral,up=up} end
if mode == 'axis' then
    local frame = assert(capture('north','ModelObject'))
    assert(frame.name=='north' and frame.id==1 and frame.map_generation==17)
    assert(frame.origin.x==1 and frame.origin.y==2 and frame.origin.z==3)
    assert(frame.forward.z==1 and frame.forward.x==0 and frame.lateral.x==1)
    local target=assert(frame:to_world(local_(5,-3,2)))
    assert(target.x==-2 and target.y==4 and target.z==8)
    local offset=assert(frame:to_local(target))
    assert(offset.forward==5 and offset.lateral==-3 and offset.up==2)
    frame.origin.x=99
    frame.forward.z=0
    assert(assert(frame:to_world(local_(0,0,0))).x==1)
    assert(dluma.cond.distance('north','north',{relation='equal',distance=0})())
elseif mode == 'rotation' then
    local east = assert(dluma.world.find('east'))
    local frame=assert(capture(east))
    assert(frame.forward.x==1 and frame.forward.y==0 and frame.forward.z==0 and frame.lateral.z==-1)
    local target=assert(frame:to_world(local_(5,2,-2)))
    assert(target.x==6 and target.y==0 and target.z==1)
    local diagonal=assert(capture('diagonal'))
    local point=world(-8,23,11)
    local offset=assert(diagonal:to_local(point))
    local result=assert(diagonal:to_world(offset))
    assert(near(result.x,point.x) and near(result.y,point.y) and near(result.z,point.z))
elseif mode == 'invalid' then
    for _, invalid in ipairs({'', 'north\0bad', string.rep('a',96), 12,{}}) do
        want_code('invalid_anchor',capture(invalid))
    end
    want_code('invalid_anchor',capture('north',false))
    local frame=assert(capture('north'))
    want_code('invalid_anchor_point',frame:to_local(world('1',2,3)))
    want_code('invalid_anchor_point',frame:to_local(world(math.huge,0,0)))
    want_code('invalid_anchor_point',frame:to_local(world(1000001,0,0)))
    want_code('invalid_anchor_offset',frame:to_world(local_(0/0,0,0)))
    want_code('invalid_anchor_offset',frame:to_world(local_(nil,0,0)))
    want_code('invalid_anchor_offset',frame:to_world(local_(0,9999999,0)))
    want_code('anchor_coordinate_out_of_range',frame:to_world(local_(3000000,0,0)))
elseif mode == 'class_missing' then
    want_code('wrong_object_class',capture('north','Other'))
    want_code('object_not_found',capture('not-authored'))
elseif mode == 'vertical' then
    want_code('anchor_horizontal_forward_unavailable',capture('vertical'))
elseif mode == 'blocked' then
    want_code('permission_denied',capture('north'))
elseif mode == 'read_failed' then
    assert(want_code('world_forward_unavailable',capture('north')).retryable)
elseif mode == 'changed' then
    assert(want_code('stale_object_handle',capture('north')).retryable)
elseif mode == 'reload' then
    local old=assert(dluma.world.find('north'))
    assert(capture(old).origin.x==1)
    mod:on_map_load(function(ctx)
        assert(ctx.map_generation==18 and ctx.map=='SameRoom')
        assert(want_code('stale_object_handle',capture(old)).retryable)
        local after=assert(capture('north'))
        assert(after.map_generation==18 and after.origin.x==11)
        dluma.log('info','reload-fixture-ok')
    end)
else
    error('unexpected fixture mode: '..mode)
end
return mod
