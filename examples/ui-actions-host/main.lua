-- The two windows each own an "apply" button. Only the Journal confirms.
local xui, std = dluma.xui, dluma.std
local skills = std.new_skill_registry()
local skill = assert(skills.register({
  id="example:craft", label="Craft",
  skills={{id="repair", label="Repair", max_rank=1, cost=1, action="example:repair"}},
}, {100}, {points=1}))
local grants, previews, confirmations = 0, 0, 0
local reopened = 0
local show_details = false
assert(skill.bind_action("example:repair", function()
  grants = grants + 1
  return true
end))

local ranks = std.new_project_rank_registry()
assert(ranks.register({id="example:craft", label="Craft", visible=true}, skill))
local menu = assert(xui.new_project_rank_menu(ranks))
assert(menu.select_rank("example:craft"))

local ticket
local loadout = assert(xui.bind_action("loadout", "apply", "example:preview", function(action, event)
  previews = previews + 1
  local plan, result = menu.preview_purchase("repair")
  ticket = plan and result or nil
  print(action, event.screen, event.serial, plan and "Repair costs 1 point" or result.code)
end))
local journal = assert(xui.bind_action("journal", "apply", "example:confirm", function(action, event)
  confirmations = confirmations + 1
  if not ticket then
    print(action, event.screen, event.serial, "Preview an upgrade first")
    return
  end
  local pending = ticket
  ticket = nil
  local ok, issue = menu.confirm(pending)
  print(action, event.screen, event.serial, ok and "Repair learned" or issue.code)
end))

-- Called by this example host's --verify mode.
function verify_actions_example()
  assert(previews == 1 and confirmations == 1 and grants == 1)
  local state = skill.snapshot().skills
  assert(state.ranks.repair == 1 and state.points == 0)
  assert(xui.action_status("MenuSkills.xui").reason == "unsupported")
end

function verify_retired_example()
  assert(xui.action_status("loadout").reason == "not_ready")
  assert(xui.action_status("journal").available)
  local closed, issue = xui.bind_action("loadout", "apply", "example:closed", function() end)
  assert(closed == nil and issue.code == "not_ready")
  assert(grants == 1)
  print("loadout not_ready", "journal available")
end

-- The host recreates Loadout with the same control ID and a new owner.
local fresh_loadout
function bind_reopened_example()
  local status = assert(xui.action_status("loadout"))
  assert(status.available and status.generation ~= 1)
  fresh_loadout = assert(xui.bind_action("loadout", "apply", "example:toggle-details",
    function(action, event)
      reopened = reopened + 1
      local before = show_details
      show_details = not show_details
      print(action, event.screen, "generation", event.generation, "serial", event.serial,
        "before", tostring(before), "after", tostring(show_details), "changes", reopened)
    end))
  -- The old handle remains harmless even when the host reuses its slot.
  assert(loadout.close())
end

function details_value()
  return show_details
end

function verify_reopened_example()
  assert(previews == 1 and confirmations == 1 and grants == 1 and reopened == 2)
  assert(show_details == false)
  assert(fresh_loadout.close())
  print("reopened owner verified", "changes", reopened, "details", tostring(show_details))
end
