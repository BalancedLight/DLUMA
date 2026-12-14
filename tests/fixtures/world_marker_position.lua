local mod = dluma.mod()
local mode = dluma.current_project()
local read = assert(dluma.world.marker_position, "named marker API missing")
local expected = {
  denied = "permission_denied", no_map = "not_ready",
  legacy = "unsupported_capability", wrong_thread = "wrong_thread",
  missing = "not_found", ambiguous = "ambiguous", wrong_class = "wrong_object_class",
  no_receiver = "world_position_unavailable", stale = "stale_map_generation",
  indexing = "world_index_not_ready", malformed = "invalid_host_result",
}
local retry = {no_map=true, wrong_thread=true, missing=true, no_receiver=true, stale=true, indexing=true}
local function check_xyz(point, generation)
  assert(point and point.x == 14.5 and point.y == -6 and point.z == 32.25)
  assert(point.map_generation == generation)
  assert(not pcall(function() point.x = 0 end))
end
if mode == "lifecycle" then
  local first
  mod:on_map_load(function()
    local point = assert(read("FinaleArrival"))
    assert(dluma.map.is_current(point.map_generation))
    if not first then
      check_xyz(point, 17)
      first = point
    else
      check_xyz(point, 18)
      assert(not dluma.map.is_current(first.map_generation))
    end
  end)
  mod:on_map_unload(function()
    local point, err = read("FinaleArrival")
    assert(point == nil and err.code == "not_ready" and err.retryable)
  end)
elseif mode == "invalid" then
  local function invalid(...)
    local point, err = read(...)
    assert(point == nil and err.code == "invalid_argument")
  end
  invalid()
  invalid(true)
  invalid("")
  invalid("Finale\0Arrival")
  invalid(string.rep("x",96))
  invalid("FinaleArrival","")
  invalid("FinaleArrival",string.char(127))
  invalid("FinaleArrival",string.rep("x",96))
  invalid("FinaleArrival",{},1)
else
  local filter
  if mode == "match" or mode == "ambiguous" then filter = "ModelObject" end
  if mode == "wrong_class" then filter = "SensorArea" end
  local name = mode == "missing" and "finalearrival" or "FinaleArrival"
  local point, err = read(name, filter)
  if expected[mode] then
    assert(point == nil and err.code == expected[mode], tostring(err and err.code))
    assert(err.retryable == (retry[mode] == true))
  else
    check_xyz(point,17)
  end
end
return mod
