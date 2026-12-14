local project = dluma.current_project()
local position = project:sub(1, 10) == "position__"
local mode = position and project:sub(11) or project
local read
if position then read = dluma.player.position else read = dluma.player.control_forward end
assert(type(read) == "function", position and "position API missing" or "control forward API missing")
local mod = dluma.mod()
local expected = {
  denied = "permission_denied",
  editor = "unsupported_capability",
  no_map = "not_ready",
  retired = "stale_map_generation",
  missing = position and "player_position_unavailable" or "player_control_forward_unavailable",
  legacy = "unsupported_capability",
  unsupported = "unsupported_capability",
  malformed_size = "invalid_host_result",
  malformed_nan = "invalid_host_result",
  malformed_norm = "invalid_host_result",
  malformed_range = "invalid_host_result",
}
if mode == "lifecycle" then
  local first
  mod:on_map_load(function()
    local direction = assert(read())
    if not first then
      first = direction
      assert(direction.map_generation == 17)
      assert(dluma.map.is_current(direction.map_generation))
    else
      assert(direction.map_generation == 18)
      assert(not dluma.map.is_current(first.map_generation))
    end
  end)
  mod:on_map_unload(function()
    local direction, problem = read()
    assert(direction == nil and problem.code == "not_ready")
  end)
else
  local sample, problem
  if mode == "invalid_argument" then
    sample, problem = read("anything")
    assert(sample == nil and problem.code == "invalid_argument")
  else
    sample, problem = read()
    if expected[mode] then
      assert(sample == nil and problem.code == expected[mode], tostring(problem and problem.code))
      assert(problem.retryable == (mode == "no_map" or mode == "retired" or mode == "missing"))
    else
      assert(sample and problem == nil)
      if position then
        if mode == "origin" then
          assert(sample.x == 0 and sample.y == 0 and sample.z == 0)
        else
          assert(sample.x == 23.5 and sample.y == -42 and sample.z == 5.25)
        end
      else
        assert(sample.x == 0.0 and math.abs(sample.y + 0.6) < 0.00001)
        assert(math.abs(sample.z - 0.8) < 0.00001)
      end
      assert(sample.map_generation == 17)
      assert(not pcall(function() sample.x = 100 end))
    end
  end
end
return mod
