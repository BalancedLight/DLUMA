local progression = assert(dluma.std.new_skill_progression({id="lab:magic",label="Magic",skills={
  {id="spark",label="Spark"}
}}, {100}))
local values, calls = {}, {}
local missing, fail_reset = true, false
local mock = {}
function mock.get_property(path,property,screen)
  assert(path == "/screen/ApiLabMagicPage" and property == "visible" and screen == "MenuSkills.xui")
  if missing then return nil,{code="not_found"} end
  return false
end
function mock.show(path,screen) assert(screen == "MenuSkills.xui"); values[path]=true; calls[#calls+1]=path; return true end
function mock.hide(path,screen) assert(screen == "MenuSkills.xui"); values[path]=false; calls[#calls+1]=path; return true end
function mock.reset(path,screen)
  assert(screen == "MenuSkills.xui")
  if fail_reset and path == "/screen/ApiLabMagicPage" then return nil,{code="retry"} end
  values[path]=nil
  return true
end
local page = assert(new_magic_page(progression,mock))
local result, problem = page.refresh()
assert(not result and problem.code == "not_found" and #calls == 0)
missing = false
assert(progression.grant_xp(25))
assert(page.refresh() == 8)
local base = "/screen/ApiLabMagicPage/MagicXP/Fill"
assert(values[base.."01"] and values[base.."02"] and not values[base.."03"])
assert(page.refresh() == 0)
assert(progression.grant_xp(25))
assert(page.refresh() == 2 and values[base.."03"] and values[base.."04"])
assert(page.show() and values["/screen/ApiLabMagicPage"])
fail_reset = true
local not_closed, retry = page.close()
assert(not not_closed and retry.code == "retry")
fail_reset = false
assert(page.close())
assert(next(values) == nil)
local closed, closed_issue = page.refresh()
assert(not closed and closed_issue.code == "magic_page_closed")
