-- Workshop quest example: play a registered cue at a uniquely named ModelObject.
local mod = dluma.mod()
local marker_class = "ModelObject"

local function skipped(stage,code)
    dluma.log("warn","marker audio: " .. stage .. " skipped (" .. code .. ")")
end

local function code_of(problem)
    return problem and problem.code or "unconfirmed"
end

local function valid(args)
    if type(args) ~= "table" or type(args.marker) ~= "string" or args.marker == "" or
       type(args.cue) ~= "string" or args.cue == "" then return false end
    for key in pairs(args) do
        if key ~= "marker" and key ~= "cue" and key ~= "volume" then return false end
    end
    return args.volume == nil or
        (type(args.volume) == "number" and args.volume >= 0 and args.volume <= 2)
end

assert(mod:handle("play-at-marker",function(_,event)
    local args = event.arguments
    if not valid(args) then skipped("arguments","invalid_argument"); return end

    local map, map_error = dluma.map.current()
    if not map then skipped("map",code_of(map_error)); return end
    if event.map_generation ~= map.map_generation then
        skipped("map","stale_map_generation"); return
    end
    local marker, marker_error = dluma.world.marker_position(args.marker,marker_class)
    if not marker then skipped("marker",code_of(marker_error)); return end
    if marker.map_generation ~= map.map_generation or not dluma.map.is_current(map) then
        skipped("map","stale_map_generation"); return
    end

    -- The marker result is read-only; play_3d needs a plain XYZ table.
    local ok, audio_error = dluma.audio.play_3d(args.cue,{
        x=marker.x, y=marker.y, z=marker.z,
    },{volume=args.volume})
    if ok then
        dluma.log("info","marker audio: positional submission accepted")
    else
        -- Never replace a failed/uncertain 3D cue with a second or 2D play.
        skipped("audio",code_of(audio_error))
    end
end))

return mod
