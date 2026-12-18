-- Exercise the embedded skill API inside the production helper's sandbox.
assert(getmetatable == nil and setmetatable == nil and rawget == nil)
local magic_tree = {id="test:magic",label="Magic",skills={
  {id="spark",label="Spark",description="Cast a spark",icon="magic_spark",action="test:spark"},
  {id="flare",label="Flare",icon="magic_flare",requires={"spark"}}
}}
local magic = assert(dluma.std.new_skill_session(magic_tree,{},1))
assert(type(magic.describe_tree) == "function", "custom tree presentation missing")
local view = assert(magic.describe_tree())
assert(view.id == "test:magic" and view.label == "Magic" and view.points == 1)
assert(#view.skills == 2 and view.skills[1].icon == "magic_spark")
assert(view.skills[1].description == "Cast a spark" and view.skills[1].cost == 1)
assert(not view.skills[1].can_unlock and view.skills[1].reason == "skill_action_missing")
assert(view.skills[2].reason == "skill_prerequisite_missing")
view.skills[2].requires[1] = "other"
assert(magic.bind_action("test:spark", function() end))
assert(magic.describe_tree().skills[1].can_unlock)
assert(magic.unlock("spark"))
view = assert(magic.describe_tree())
assert(view.skills[1].rank == 1 and view.skills[1].active and view.skills[1].reason == "skill_max_rank")
assert(view.skills[2].requires[1] == "spark" and view.skills[2].reason == "skill_points_insufficient")
assert(magic.grant_points(1) and magic.set_enabled("flare", false))
assert(magic.describe_tree().skills[2].reason == "skill_disabled")
assert(magic.set_enabled("flare", true) and magic.describe_tree().skills[2].can_unlock)
assert(magic.close())
local no_view, closed_view = magic.describe_tree()
assert(not no_view and closed_view.code == "skill_session_closed")
local skill_fixture = {id="test:tree",label="Tree",skills={
  {id="step",label="Step",action="test:step"}
}}
local skill_session = assert(dluma.std.new_skill_session(skill_fixture,{},1))
local skill_calls = 0
assert(skill_session.bind_action("test:step",function() skill_calls=skill_calls+1 end))
assert(skill_session.unlock("step").points == 0 and skill_calls == 1)
assert(type(skill_session.list_skills) == "function", "custom skill state query missing")
local owned = assert(skill_session.list_skills(true))
assert(#owned == 1 and owned[1].id == "step" and owned[1].rank == 1)
assert(owned[1].enabled and owned[1].active and owned[1].max_rank == 1)
owned[1].rank = 99
assert(skill_session.set_enabled("step", false))
local disabled_skill = assert(skill_session.list_skills(true))[1]
assert(disabled_skill.rank == 1 and not disabled_skill.enabled and not disabled_skill.active)
assert(skill_session.snapshot().ranks.step == 1 and skill_session.snapshot().points == 0)
assert(skill_session.set_enabled("step", true) and skill_session.list_skills(true)[1].active)
local fresh = assert(dluma.std.new_skill_session(skill_fixture,{},1))
assert(#fresh.list_skills(true) == 0 and not fresh.list_skills()[1].active)
assert(fresh.set_enabled("step", false))
local ignored, unavailable_skill = fresh.unlock("step")
assert(not ignored and unavailable_skill.code == "skill_disabled" and fresh.snapshot().points == 1)
local changed, bad_toggle = fresh.set_enabled("step", "false")
assert(not changed and bad_toggle.code == "invalid_skill_enabled_state")
local unknown, unknown_toggle = fresh.set_enabled("missing", true)
assert(not unknown and unknown_toggle.code == "unknown_skill")
assert(fresh.close())
local unavailable_list, closed_list = fresh.list_skills()
assert(not unavailable_list and closed_list.code == "skill_session_closed")
local override_tree = {id="test:override",label="Override",skills={
  {id="step",label="Step",action="test:step",max_rank=2},
  {id="sibling",label="Sibling",action="test:step"}
}}
local custom = assert(dluma.std.new_skill_session(override_tree,{},3))
assert(type(custom.set_unlock_handler) == "function", "custom unlock override missing")
assert(type(custom.preview_unlock) == "function", "custom skill unlock preview missing")
local no_handler, missing_handler = custom.preview_unlock("step")
assert(not no_handler and missing_handler.code == "skill_action_missing")
assert(custom.set_enabled("step", false))
local no_preview, disabled_preview = custom.preview_unlock("step")
assert(not no_preview and disabled_preview.code == "skill_disabled")
assert(custom.set_enabled("step", true))
local shared_calls, override_calls = 0, 0
assert(custom.bind_action("test:step", function() shared_calls=shared_calls+1 end))
assert(custom.set_unlock_handler("step", function(event)
  assert(event.skill_id == "step" and event.previous_rank == 0 and event.rank == 1)
  override_calls = override_calls + 1
  return false
end))
local preview = assert(custom.preview_unlock("step"))
assert(preview.rank == 1 and preview.cost == 1 and preview.points == 2 and preview.ranks.step == 1)
preview.ranks.step = 100
assert(override_calls == 0 and shared_calls == 0 and custom.snapshot().points == 3
  and not custom.snapshot().ranks.step)
local veto, veto_issue = custom.unlock("step")
assert(not veto and veto_issue.code == "skill_action_rejected")
assert(custom.snapshot().points == 3 and not custom.snapshot().ranks.step and shared_calls == 0)
assert(custom.set_unlock_handler("step", function() override_calls=override_calls+1 end))
assert(custom.unlock("step").rank == 1 and shared_calls == 0 and override_calls == 2)
assert(custom.unlock("sibling").rank == 1 and shared_calls == 1)
assert(custom.set_unlock_handler("step",nil))
assert(custom.unlock("step").rank == 2 and shared_calls == 2 and override_calls == 2)
assert(custom.snapshot().points == 0)
local uses = 0
assert(type(custom.set_use_handler) == "function", "custom skill use API missing")
assert(custom.set_use_handler("step", function(event)
  assert(event.tree_id == "test:override" and event.skill_id == "step" and event.rank == 2)
  local nested, busy = custom.use_skill("step")
  assert(not nested and busy.code == "skill_session_busy")
  uses=uses+1
end))
assert(custom.use_skill("step").rank == 2 and uses == 1)
assert(custom.snapshot().points == 0 and custom.snapshot().ranks.step == 2 and shared_calls == 2)
assert(custom.set_enabled("step", false))
local no_use, no_use_issue = custom.use_skill("step")
assert(not no_use and no_use_issue.code == "skill_disabled" and uses == 1)
assert(custom.set_enabled("step", true))
assert(custom.set_use_handler("step", function() return false end))
local declined_use, declined_issue = custom.use_skill("step")
assert(not declined_use and declined_issue.code == "skill_use_rejected")
assert(custom.set_use_handler("step", function() error("broken use") end))
local broken_use, broken_issue = custom.use_skill("step")
assert(not broken_use and broken_issue.code == "skill_use_failed")
assert(custom.set_use_handler("step", nil))
local missing_use, missing_issue = custom.use_skill("step")
assert(not missing_use and missing_issue.code == "skill_use_missing")
local unlearned = assert(dluma.std.new_skill_session(override_tree,{},3))
assert(unlearned.set_use_handler("step", function() uses=uses+1 end))
local unlearned_use, unlearned_issue = unlearned.use_skill("step")
assert(not unlearned_use and unlearned_issue.code == "skill_not_owned" and uses == 1)
assert(unlearned.close())
local closed_use, closed_issue = unlearned.use_skill("step")
assert(not closed_use and closed_issue.code == "skill_session_closed")
-- Gameplay XP can fund an unlock without replacing the active skill session.
local earned = assert(dluma.std.new_skill_session(override_tree,{},0))
assert(type(earned.grant_points) == "function", "custom skill point award missing")
local funded_calls = 0
assert(earned.bind_action("test:step",function() funded_calls=funded_calls+1 end))
local unfunded, short = earned.unlock("step")
assert(not unfunded and short.code == "skill_points_insufficient")
local bank = assert(earned.grant_points(2))
assert(bank.points == 2 and not bank.ranks.step and funded_calls == 0)
bank.points = 99
assert(earned.unlock("step").points == 1 and funded_calls == 1)
local rejected_points, bad_points = earned.grant_points(-1)
assert(not rejected_points and bad_points.code == "invalid_skill_points_amount")
local rejected_overflow, bad_overflow = earned.grant_points(1000000000)
assert(not rejected_overflow and bad_overflow.code == "skill_points_overflow")
assert(earned.snapshot().points == 1 and earned.snapshot().ranks.step == 1)
assert(earned.close())
local closed_points, points_closed = earned.grant_points(1)
assert(not closed_points and points_closed.code == "skill_session_closed")
-- One save payload holds both tree XP and acquired skill state.
assert(type(dluma.std.encode_skill_save) == "function", "combined custom skill save missing")
local save_curve = {100,150}
local saved_xp = {tree_id=override_tree.id,level=2,xp=25}
local saved_skills = {tree_id=override_tree.id,points=3,ranks={step=2,sibling=1}}
local blob = assert(dluma.std.encode_skill_save(override_tree,save_curve,saved_xp,saved_skills))
assert(#blob <= 1024 and blob == dluma.std.encode_skill_save(override_tree,save_curve,
  saved_xp,{tree_id=override_tree.id,points=3,ranks={sibling=1,step=2}}))
local decoded = assert(dluma.std.decode_skill_save(override_tree,save_curve,blob))
assert(decoded.progression.xp == 25 and decoded.progression.level == 2)
assert(decoded.skills.points == 3 and decoded.skills.ranks.step == 2 and decoded.skills.ranks.sibling == 1)
assert(dluma.std.new_skill_session(override_tree,decoded.skills.ranks,decoded.skills.points).list_skills(true)[1].active)
local invalid_save, invalid_save_issue = dluma.std.decode_skill_save(override_tree,save_curve,blob.."step=2\n")
assert(not invalid_save and invalid_save_issue.code == "invalid_skill_save")
local truncated_save, truncated_issue = dluma.std.decode_skill_save(override_tree,save_curve,blob:sub(1,-2))
assert(not truncated_save and truncated_issue.code == "invalid_skill_save")
local wrong_save, wrong_issue = dluma.std.decode_skill_save(skill_fixture,save_curve,blob)
assert(not wrong_save and wrong_issue.code == "invalid_skill_save")
local invalid_state, state_issue = dluma.std.encode_skill_save(override_tree,save_curve,
  saved_xp,{tree_id=override_tree.id,points=3,ranks={step=99}})
assert(not invalid_state and state_issue.code == "invalid_skill_save")
local oldver, version_issue = dluma.std.decode_skill_save(override_tree,save_curve,blob:gsub("^DLS1","DLS9"))
assert(not oldver and version_issue.code == "unsupported_skill_save_version")
local big_tree = {id="test:big",label="Big",skills={}}
local big_ranks = {}
for i=1,12 do
  local key=("skill%02d"):format(i)..string.rep("x",80)
  big_tree.skills[i]={id=key,label="Big Skill"}
  big_ranks[key]=1
end
local large, large_issue = dluma.std.encode_skill_save(big_tree,{100},
  {tree_id=big_tree.id,level=1,xp=0},{tree_id=big_tree.id,points=0,ranks=big_ranks})
assert(not large and large_issue.code == "skill_save_too_large")
-- The rank watcher observes values supplied by the caller; it does not buy or grant skills.
local events = {}
local watch = assert(dluma.std.new_skill_rank_watcher("step", 3, function(event)
  events[#events+1] = event
end))
assert(watch.sample(11, 1).kind == "baseline" and #events == 0)
assert(watch.sample(11, 1).kind == "unchanged" and #events == 0)
assert(watch.sample(11, 2).kind == "advanced" and #events == 1)
assert(events[1].previous_rank == 1 and events[1].rank == 2 and events[1].generation == 11)
assert(watch.sample(11, 2).kind == "unchanged" and #events == 1)
local stale, stale_err = watch.sample(10, 3)
assert(stale == nil and stale_err.code == "stale_skill_observation" and #events == 1)
assert(watch.sample(12, 3).kind == "baseline" and #events == 1)
assert(watch.sample(12, 1).kind == "reset" and #events == 1)
assert(watch.sample(12, 3).kind == "resync" and #events == 1)
local bad_sample, sample_err = watch.sample(12, 4)
assert(bad_sample == nil and sample_err.code == "invalid_skill_observation")
local attempts, failing = 0, nil
failing = assert(dluma.std.new_skill_rank_watcher("step", 2, function()
  attempts = attempts + 1
  local nested, issue = failing.sample(2, 2)
  assert(not nested and issue.code == "skill_observer_busy")
  error("test observer failure")
end))
assert(failing.sample(2, 0))
local failed, failure = failing.sample(2, 1)
assert(not failed and failure.code == "skill_observer_failed" and attempts == 1)
assert(failing.sample(2, 1).kind == "unchanged" and attempts == 1)
assert(failing.close())
local closed, closed_issue = failing.sample(2, 2)
assert(not closed and closed_issue.code == "skill_observer_closed")
-- Separate custom XP curves, deliberate/automatic advances, and save round-trip.
local progression = assert(dluma.std.new_skill_progression(skill_fixture,{100,150}))
local meter_calls = {}
local offline = {code="not_ready",retryable=true}
local fail_second = true
local paths = {"MagicXP/Fill01","MagicXP/Fill02","MagicXP/Fill03","MagicXP/Fill04"}
assert(type(progression.bind_xp_bar) == "function", "XP bar binding missing")
local rejected, duplicate = progression.bind_xp_bar({"same","same"}, function() error("unexpected write") end)
assert(not rejected and duplicate.code == "invalid_skill_xp_bar")
local bar = assert(progression.bind_xp_bar(paths, function(path, value)
  meter_calls[#meter_calls+1] = {path,value}
  if fail_second and path == "MagicXP/Fill02" then return nil,offline end
  return true
end))
paths[1] = "not-the-bound-path"
local incomplete, problem = bar.refresh()
assert(not incomplete and problem == offline and #meter_calls == 2)
fail_second = false
assert(bar.refresh() == 3 and #meter_calls == 5)
assert(meter_calls[1][1] == "MagicXP/Fill01" and meter_calls[1][2] == 0)
assert(meter_calls[3][1] == "MagicXP/Fill02" and meter_calls[5][2] == 0)
assert(bar.refresh() == 0)
assert(progression.grant_xp(35).xp == 35 and bar.refresh() == 2)
assert(meter_calls[6][2] == 1 and math.abs(meter_calls[7][2] - 0.4) < 1e-9)
assert(progression.remove_xp(10).xp == 25 and bar.refresh() == 1 and meter_calls[8][2] == 0)
assert(bar.invalidate() and bar.refresh() == 4)
assert(progression.remove_xp(25).xp == 0)
local visibility = {}
assert(type(progression.bind_xp_visibility) == "function", "XP visibility binding missing")
local visible = assert(progression.bind_xp_visibility({"A","B","C","D"}, function(path, value)
  assert(type(value) == "boolean")
  visibility[#visibility+1] = {path,value}
  return true
end))
assert(visible.refresh() == 4 and visibility[4][2] == false)
assert(progression.grant_xp(10).xp == 10 and visible.refresh() == 0)
assert(progression.grant_xp(3).xp == 13 and visible.refresh() == 1)
assert(visibility[5][1] == "A" and visibility[5][2] == true)
assert(progression.grant_xp(10).xp == 23 and visible.refresh() == 0)
assert(progression.remove_xp(13).xp == 10 and visible.refresh() == 1 and not visibility[6][2])
assert(visible.invalidate() and visible.refresh() == 4)
assert(progression.remove_xp(10).xp == 0)
local other_tree = {id="test:other",label="Other",skills=skill_fixture.skills}
local other_xp = assert(dluma.std.new_skill_progression(other_tree,{40}))
assert(progression.next_level().required_xp == 100)
assert(progression.next_level().remaining_xp == 100)
assert(progression.next_level().fraction == 0)
local empty = assert(progression.xp_segments(4))
assert(#empty == 4 and empty[1] == 0 and empty[4] == 0)
local invalid_segments, segment_err = progression.xp_segments(0)
assert(not invalid_segments and segment_err.code == "invalid_skill_xp_segments")
local blocked, need = progression.level_up()
assert(not blocked and need.code == "skill_xp_insufficient")
assert(progression.grant_xp(70).xp == 70)
assert(progression.next_level().remaining_xp == 30)
assert(math.abs(progression.next_level().fraction - 0.7) < 1e-9)
local fill = assert(progression.xp_segments(4))
assert(fill[1] == 1 and fill[2] == 1 and math.abs(fill[3] - 0.8) < 1e-9 and fill[4] == 0)
fill[1] = 0
assert(progression.xp_segments(4)[1] == 1)
assert(progression.remove_xp(20).xp == 50)
assert(other_xp.snapshot().xp == 0 and other_xp.snapshot().level == 1)
assert(progression.grant_xp(80).level == 1)
local advanced = assert(progression.level_up())
assert(advanced.level == 2 and advanced.xp == 30)
assert(progression.next_level().remaining_xp == 120)
local restored = assert(dluma.std.new_skill_progression(skill_fixture,{100,150},advanced))
assert(restored.grant_xp(140,true).level == 3 and restored.snapshot().xp == 20)
assert(restored.next_level().at_max and restored.next_level().remaining_xp == 0)
assert(restored.next_level().fraction == 1 and restored.xp_segments(4)[4] == 1)
assert(restored.remove_xp(300).xp == 0 and restored.snapshot().level == 3)
local maxed, cap_err = restored.level_up()
assert(not maxed and cap_err.code == "skill_level_capped")
local wrong, wrong_err = dluma.std.new_skill_progression(other_tree,{40},advanced)
assert(not wrong and wrong_err.code == "invalid_skill_progression_state")
local malformed, curve_err = dluma.std.new_skill_progression(skill_fixture,{[2]=50})
assert(not malformed and curve_err.code == "invalid_skill_xp_curve")
local overflow, overflow_err = progression.grant_xp(1000000000)
assert(not overflow and overflow_err.code == "skill_xp_overflow" and progression.snapshot().xp == 30)
local invalid_xp, invalid_err = progression.remove_xp(-1)
assert(not invalid_xp and invalid_err.code == "invalid_skill_xp_amount")
-- A public read-only proxy has a protected metatable and is not schema data.
local bad_tree, skill_problem = dluma.std.compile_skill_tree(dluma)
assert(not bad_tree and skill_problem.code == "invalid_skill_tree")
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
