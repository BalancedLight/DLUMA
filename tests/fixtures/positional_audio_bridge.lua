-- Run against the actual registered Lua surface; only the engine host is fake.
local mod = dluma.mod()
local mode = dluma.current_project()
local spatial = dluma.audio.play_3d
assert(type(spatial) == "function", "positional audio API missing")
local point = {x=-12.5, y=0, z=25}
local function rejected(code, retryable, value, err)
    assert(value == nil and err and err.code == code, tostring(err and err.code))
    assert(err.retryable == retryable)
end
local expected = {
    denied = {"permission_denied", false}, global = {"scope_denied", false},
    editor = {"unsupported_capability", false}, no_map = {"not_ready", false},
    legacy = {"unsupported_capability", false}, missing = {"audio_cue_unavailable", false},
    not_ready = {"audio_not_ready", true}, wrong_thread = {"wrong_thread", true},
    stale = {"stale_map_generation", false}, uncertain = {"audio_start_unconfirmed", false},
    no_ack = {"audio_start_unconfirmed", false},
}
if mode == "invalid" then
    for _, event in ipairs({"", "../sound", "map/cue", "map\\cue", ".wav", "a..b", "x.", "a\0b", string.rep("x",128)}) do
        rejected("invalid_argument", false, spatial(event, point))
    end
    for _, value in ipairs({"25", true, math.huge, -math.huge, 0/0, 1000000.001, -1000000.001}) do
        rejected("invalid_argument", false, spatial("known.wav", {x=25,y=value,z=25}))
    end
    for _, gain in ipairs({"1", false, -0.1, 2.01, 0/0}) do
        rejected("invalid_argument", false, spatial("known.wav", point, {volume=gain}))
    end
    rejected("invalid_argument", false, spatial("known.wav", {x=25,y=2}))
    rejected("invalid_argument", false, spatial("known.wav", point, {loop=true}))
    rejected("invalid_argument", false, spatial("known.wav", point, nil, 1))
    rejected("invalid_argument", false, spatial("known.wav", point, false))
    rejected("unsupported_bus", false, spatial("known.wav", point, {bus="sfx"}))
    rejected("unsupported_bus", false, spatial("known.wav", point, {bus="music"}))
    rejected("unsupported_bus", false, spatial("known.wav", point, {bus=false}))
elseif mode == "lifecycle" then
    mod:on_map_load(function(ctx)
        if ctx.map_generation == 19 then
            rejected("not_ready", false, spatial("known.wav", point))
        else
            assert(spatial("known.wav", point) == true)
        end
    end)
    mod:on_map_unload(function() rejected("not_ready", false, spatial("known.wav", point)) end)
    mod:on_unload(function() rejected("not_ready", false, spatial("known.wav", point)) end)
elseif mode == "gain_edges" then
    assert(spatial("known.wav", point, {volume=0}))
    assert(spatial("known.wav", point, {volume=2}))
elseif mode == "coords" then
    assert(spatial("known.wav", {x=-1000000,y=1000000,z=0}))
elseif mode == "authored" then
    assert(spatial("known.wav", point, {volume=0.75,bus="authored"}) == true)
elseif mode == "radio" then
    assert(dluma.audio.play_radio_dialog("Announcer", "scene_test") == true)
    local value, err = dluma.audio.play("known.wav")
    assert(value == nil and err, "registered cue surface unexpectedly opened")
    assert(spatial("known.wav", point) == true)
elseif expected[mode] then
    local code, retryable = table.unpack(expected[mode])
    rejected(code, retryable, spatial(mode=="missing" and "nothing_here" or "known.wav", point))
else
    assert(spatial("known.wav", point) == true)
end
return mod
