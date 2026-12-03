local generation, active = 7, true
local positions, reads, player_reads = {}, {}, 0
local function point(x,y,z,stamp)
    return {x=x,y=y,z=z,map_generation=stamp}
end
local function clear()
    generation, active = 7, true
    positions, reads, player_reads = {}, {}, 0
end
local runtime_map = {
    current = function()
        if active then return {map_generation=generation} end
    end,
    is_current = function(stamp) return active and stamp == generation end,
}
dluma = {
    _source_fingerprint = function() return 17 end,
    hud = {}, map = runtime_map,
    player = {position = function() player_reads = player_reads + 1; return point(1, 2, 3) end},
    world = {marker_position = function(name, class)
        reads[#reads+1] = {name,class}
        local found = positions[name]
        if type(found) == "function" then return found() end
        if found then return found end
        return nil, {code="not_found",object_name=name}
    end},
}
local function within_marker_regressions(std)
    local check = std.player_within_marker
    assert(type(check) == 'function','missing player_within_marker helper')
    local scope = 'map'
    dluma.script_scope = function() return scope end
    local read_player = dluma.player.position
    local map_current, is_current = runtime_map.current, runtime_map.is_current
    local function error_is(code,wants_retry,value,problem)
        assert(value==nil and type(problem)=='table' and problem.code==code,
               'expected '..code..', got '..tostring(problem and problem.code))
        if wants_retry ~= nil then assert(problem.retryable==wants_retry) end
        return problem
    end
    local function resolved(wanted,value,problem)
        assert(type(value)=='boolean' and value==wanted and problem==nil)
    end

    clear()
    positions.Bridge = point(2,2.5,6,7)
    resolved(true, check('Bridge',4,0.5,'ModelObject'))
    assert(player_reads==1 and #reads==1 and reads[1][1]=='Bridge' and reads[1][2]=='ModelObject')
    print('PASS marker-cylinder-same-floor')
    positions.Bridge = point(1,4.01,3,7)
    resolved(false, check('Bridge',2,2))
    positions.Bridge = point(5.01,2,3,7)
    resolved(false, check('Bridge',4,2))
    print('PASS marker-cylinder-separate-floors')
    positions.Bridge = point(4,0,7,7)
    resolved(true, check('Bridge',5,2))
    resolved(false, check('Bridge',4.999,2))
    resolved(false, check('Bridge',5,1.999))
    positions.Bridge = point(1,2,3,7)
    resolved(true, check('Bridge',0,0))
    print('PASS marker-cylinder-inclusive-boundaries')

    clear()
    positions.Bridge = point(1,2,3,7)
    local p = error_is('marker_not_found',true,check('bridge',1,1))
    assert(p.object_name=='bridge' and #reads==1 and player_reads==1)
    positions.Later = function() return nil,{code='object_not_found'} end
    error_is('marker_not_found',true,check('Later',1,1))
    positions.MissingXYZ = function() return nil end
    error_is('marker_position_unavailable',true,check('MissingXYZ',1,1))
    dluma.player.position = function() return nil,{code='local_player_unavailable',retryable=false} end
    error_is('local_player_unavailable',true,check('Bridge',1,1))
    dluma.player.position = function() return nil end
    error_is('local_player_unavailable',true,check('Bridge',1,1))
    assert(#reads==3, 'missing player must not query any marker')
    dluma.player.position=read_player
    print('PASS marker-cylinder-retryable-absence')

    clear()
    local denied = {code='permission_denied',permission='player.read',retryable=false}
    dluma.player.position=function() return nil,denied end
    assert(error_is('permission_denied',false,check('Bridge',1,1))==denied and #reads==0)
    dluma.player.position=read_player
    for _,code in ipairs({'duplicate_object_name','wrong_object_class','permission_denied','unsupported_capability'}) do
        local result={code=code, object_name='Bridge'}
        positions.Bridge=function() return nil,result end
        assert(error_is(code,nil,check('Bridge',1,1))==result)
    end
    print('PASS marker-cylinder-preserves-errors')

    clear()
    dluma.player.position=function() generation=8; return point(1,2,3,7) end
    error_is('stale_map_generation',true,check('Bridge',1,1))
    assert(#reads==0)
    dluma.player.position = read_player
    clear()
    dluma.player.position = function() return point(1,2,3,6) end
    error_is('stale_map_generation',true,check('Bridge',1,1))
    dluma.player.position = read_player
    positions.Bridge = function() generation=8; return point(1,2,3,7) end
    error_is('stale_map_generation',true,check('Bridge',1,1))
    positions.Bridge = point(1,2,3,7)
    error_is('stale_map_generation',true,check('Bridge',1,1))
    positions.Bridge = point(1,2,3) -- marker copies need an exact generation.
    error_is('stale_map_generation',true,check('Bridge',1,1))
    positions.Bridge = point(1,2,3,8)
    resolved(true,check('Bridge',1,1))
    print('PASS marker-cylinder-same-name-reload')

    clear()
    for _,bad in ipairs({false,'',string.rep('a',96),'Bridge\0','Bridge\n',string.char(255)}) do
        error_is('invalid_argument',false,check(bad,1,1))
    end
    for _,bad in ipairs({false,'1',-1,math.huge,-math.huge,0/0,1000001}) do
        error_is('invalid_argument',false,check('Bridge',bad,1))
        error_is('invalid_argument',false,check('Bridge',1,bad))
    end
    error_is('invalid_argument',false,check('Bridge',1,nil))
    error_is('invalid_argument',false,check('Bridge',1,1,'Bad\nClass'))
    assert(#reads==0 and player_reads==0)
    print('PASS marker-cylinder-malformed-arguments')

    clear()
    scope='global'
    error_is('scope_denied',false,check('Bridge',1,1))
    scope='project'
    active=false
    error_is('not_ready',true,check('Bridge',1,1))
    active=true
    dluma.map=nil
    error_is('unsupported_capability',false,check('Bridge',1,1))
    dluma.map=runtime_map
    runtime_map.current=function() return true end
    error_is('invalid_host_result',false,check('Bridge',1,1))
    runtime_map.current=map_current
    runtime_map.is_current=function() return nil,{code='host_adapter_unavailable'} end
    error_is('host_adapter_unavailable',nil,check('Bridge',1,1))
    runtime_map.is_current=is_current
    assert(#reads==0)
    print('PASS marker-cylinder-scope-and-unready-host')

    clear()
    positions.Bridge=point(0,math.huge,0,7)
    error_is('invalid_position',false,check('Bridge',1,1))
    local count=#reads
    dluma.player.position=function() return point(1000001,2,3,7) end
    error_is('invalid_position',false,check('Bridge',1,1))
    assert(#reads==count)
    dluma.player.position=read_player
    print('PASS marker-cylinder-invalid-samples')
end
function run_nearest_marker_regression(exports)
    assert(type(exports.std.nearest_named_marker) == "function", "missing nearest_named_marker helper")
    local nearest = exports.std.nearest_named_marker
    clear()
    positions.Close = point(1, 5, 7, 7)
    positions.Far = point(21, 2, 3, 7)
    local hit, err = nearest({"Far","Missing","Close"}, "ModelObject")
    assert(hit and not err and hit.name=="Close" and hit.distance==5 and hit.map_generation==7)
    assert(hit.marker_position.x==1 and hit.marker_position.z==7)
    assert(hit.player_position.x==1 and hit.player_position.y==2)
    assert(player_reads==1 and #reads==3 and reads[2][2]=="ModelObject")
    positions.Close.x=58
    assert(hit.marker_position.x==1, "winner must be a copy")

    clear()
    positions.Alpha, positions.Beta = point(1,2,4,7), point(1,2,2,7)
    assert(nearest({"Beta","Alpha"}).name=="Beta")
    assert(nearest({"Alpha","Beta"}).name=="Alpha")
    positions.Exact = point(1,2,3,7)
    assert(nearest({"Alpha","Exact"}).distance==0)
    hit, err = nearest({"wrongCase","anotherMissing"})
    assert(hit==nil and err==nil)
    positions.DefinitelyMissing = function() return nil, {code="object_not_found"} end
    hit, err = nearest({"DefinitelyMissing"})
    assert(hit==nil and err==nil)

    clear()
    for _, bad in ipairs({{}, {[2]="Hole"}, {"Duplicate","Duplicate"}, {"Valid",true},
        {"BAD" .. string.char(0)}, {string.char(255)}, {"BAD\n"}, {"A", pretend=true}}) do
        hit, err=nearest(bad)
        assert(not hit and err.code=="invalid_argument")
    end
    local many={}
    for i=1,17 do many[i]="M"..i end
    hit,err=nearest(many)
    assert(not hit and err.code=="invalid_argument")
    hit,err=nearest({"Valid"},false)
    assert(not hit and err.code=="invalid_argument" and #reads==0 and player_reads==0)

    clear()
    positions.First=point(1,2,4,7)
    for _, error_code in ipairs({"duplicate_object_name","wrong_object_class",
        "world_position_unavailable","permission_denied"}) do
        positions.Uncertain=function() return nil,{code=error_code} end
        hit,err=nearest({"First","Uncertain"})
        assert(not hit and err.code==error_code, "do not name a winner from a partial scan")
    end

    clear()
    positions.First=point(1,2,4,7)
    positions.WrongGeneration=point(1,2,9,6)
    hit,err=nearest({"First","WrongGeneration"})
    assert(not hit and err.code=="stale_map_generation")
    positions.MapChange=function() generation=8; return point(3,4,5,7) end
    hit,err=nearest({"First","MapChange"})
    assert(not hit and err.code=="stale_map_generation")
    active=false
    hit,err=nearest({"First"})
    assert(not hit and err.code=="not_ready")

    clear()
    positions.Invalid=point(0,math.huge,0,7)
    hit,err=nearest({"Invalid"})
    assert(not hit and err.code=="invalid_position")
    local old=dluma.map
    dluma.map=nil
    hit,err=nearest({"First"})
    assert(not hit and err.code=="unsupported_capability")
    dluma.map=old
    local read_player = dluma.player.position
    reads={}
    dluma.player.position=function() return nil,{code="permission_denied",permission="player.read"} end
    hit,err=nearest({"First"})
    assert(not hit and err.code=="permission_denied" and err.permission=="player.read" and #reads==0)
    dluma.player.position=function() generation=8; return point(1,2,3,7) end
    hit,err=nearest({"First"})
    assert(not hit and err.code=="stale_map_generation" and #reads==0)
    dluma.player.position=read_player
    within_marker_regressions(exports.std)
    clear()
    local face=exports.std.player_facing_marker
    assert(type(face)=="function","missing player_facing_marker helper")
    local reads_forward=0
    dluma.player.control_forward=function()
        reads_forward=reads_forward+1
        return point(0,0.6,0.8,7)
    end
    positions.Front=point(1,42,8,7)
    positions.Back=point(1,2,0,7)
    positions.Flank=point(6,2,3,7)
    positions.Above=point(1,11,3,7)
    local facing=assert(face("Front",1,"ModelObject"))
    assert(facing.facing and facing.dot==1 and facing.horizontal_distance==5 and facing.map_generation==7)
    assert(reads[#reads][2]=="ModelObject")
    assert(not assert(face("Back",0)).facing and assert(face("Flank",0)).dot==0)
    local no_dir,issue=face("Above",0.5)
    assert(not no_dir and issue.code=="horizontal_direction_unavailable" and issue.retryable)
    local bad,bad_input=face("Front",1.01)
    assert(not bad and bad_input.code=="invalid_argument")
    local absent,missing=face("Missing",0.5)
    assert(not absent and missing.code=="marker_not_found" and reads_forward==3)
    local denied_issue={code="permission_denied",permission="player.read"}
    dluma.player.control_forward=function() return nil,denied_issue end
    local none,denied=face("Front",0.5)
    assert(not none and denied==denied_issue)
    dluma.player.control_forward=function() generation=8; return point(0,0,1,7) end
    local stale,changed=face("Front",0.5)
    assert(not stale and changed.code=="stale_map_generation" and changed.retryable)
    print("PASS facing-marker semantics")
    return true
end
