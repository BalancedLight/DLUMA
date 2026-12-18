-- Exercise the project entrypoint with the production progress bank and no
-- inventory adapter. The fake host keeps one scalar bank in memory.
local scalar, fail_write, logs = {}, false, {}
local map = {map = "dluma_api_lab", project = "fixture-project", map_generation = 1}
dluma = {
    hud = {},
    _source_fingerprint = function() return 7 end,
    script_scope = function() return "project" end,
    current_project = function() return "fixture-project" end,
    storage = {},
    map = {current = function() return map end},
    log = function(level, message) logs[#logs + 1] = {level = level, message = message} end,
}
function dluma.storage.get(key) return scalar[key] end
function dluma.storage.set(key, value)
    if fail_write then
        fail_write = false
        return nil, {code = "fixture_storage_failed"}
    end
    scalar[key] = value
    return true
end
local api = assert(loadfile("src/dlw_lua54_stdlib.lua"))()
dluma.std, dluma.xui = api.std, api.xui
package.preload.magic_story = function()
    return assert(loadfile("examples/api-lab/magic_story.lua"))()
end
package.preload.trial = function()
    return assert(loadfile("examples/magic-story-trial/trial.lua"))()
end
package.preload.equipment_preference = function()
    return assert(loadfile("examples/magic-story-trial/equipment_preference.lua"))()
end
package.preload.floor_recovery = function()
    return assert(loadfile("examples/magic-story-trial/floor_recovery.lua"))()
end
package.preload.skills_view = function()
    return assert(loadfile("examples/magic-story-trial/skills_view.lua"))()
end

local callbacks = {keys = {}, handlers = {}}
local mod = {}
function mod:on_map_load(fn) callbacks.load = fn; return true end
function mod:on_map_unload(fn) callbacks.unload = fn; return true end
function mod:on_key(key, fn) callbacks.keys[key] = fn; return true end
function mod:handle(name, fn) callbacks.handlers[name] = fn; return true end
dluma.mod = function() return mod end

local new_story = require("magic_story")
local story = assert(new_story(dluma.std, "magic-story-primary", {
    on_reveal = function() return true end,
    on_ward_gate = function() return true end,
}))
assert(story.signal() and story.unlock_ward() and story.close())
local original = assert(dluma.std.progress_load("magic-story-primary")).data
assert(assert(loadfile("examples/magic-story-trial/main.lua"))() == mod)
assert(callbacks.load and callbacks.unload and callbacks.keys["118"] and callbacks.keys["119"])

local function last_message()
    return assert(logs[#logs]).message
end
callbacks.load()
assert(not dluma.std.progress_load("magic-equipment-primary"))
callbacks.keys["118"](nil, false)
assert(not dluma.std.progress_load("magic-equipment-primary"))
callbacks.keys["118"](nil, true)
assert(assert(dluma.std.progress_load("magic-equipment-primary")).data == "disabled")
assert(last_message():find("equipment preference release", 1, true))

callbacks.unload()
map = {map = "example", project = "fixture-project", map_generation = 2}
local previous_log_count = #logs
callbacks.load()
assert(last_message():find("load map=example", 1, true))
local saw_release = false
for index = previous_log_count + 1, #logs do
    local row = logs[index]
    if row.message:find("equipment preference release", 1, true) then saw_release = true end
end
assert(saw_release and assert(dluma.std.progress_load("magic-equipment-primary")).data == "disabled")
callbacks.keys["119"](nil, true) -- inputs are ignored outside the story map
assert(assert(dluma.std.progress_load("magic-equipment-primary")).data == "disabled")

callbacks.unload()
map = {map = "dluma_api_lab", project = "fixture-project", map_generation = 3}
callbacks.load()
callbacks.keys["119"](nil, true)
assert(assert(dluma.std.progress_load("magic-equipment-primary")).data == "enabled")
assert(last_message():find("equipment preference re-equip", 1, true))
fail_write = true
callbacks.keys["118"](nil, true)
assert(assert(dluma.std.progress_load("magic-equipment-primary")).data == "enabled")
assert(logs[#logs].level == "warn" and last_message():find("fixture_storage_failed", 1, true))
assert(assert(dluma.std.progress_load("magic-story-primary")).data == original)
callbacks.unload()

-- Recreate the Lab script with a fixture controller and the same project bank.
local desired = {}
local fixture_equipment = {reconcile = function(snapshot, wanted)
    assert(snapshot.reveal == 2 and snapshot.skill.skills.ranks.ward == 1)
    assert(assert(dluma.std.progress_load("magic-equipment-primary")).data
        == (wanted and "enabled" or "disabled"))
    desired[#desired + 1] = wanted
    return true
end}
local new_preference = require("equipment_preference")
package.loaded.equipment_preference = function(std, story_slot, preference_slot)
    return new_preference(std, story_slot, preference_slot, fixture_equipment)
end
assert(assert(loadfile("examples/magic-story-trial/main.lua"))() == mod)
callbacks.load()
assert(#desired == 1 and desired[1] == true)
callbacks.keys["118"](nil, true)
assert(#desired == 2 and desired[2] == false)
callbacks.unload()
map = {map = "example", project = "fixture-project", map_generation = 4}
callbacks.load()
assert(#desired == 2)
callbacks.unload()
map = {map = "dluma_api_lab", project = "fixture-project", map_generation = 5}
callbacks.load()
assert(#desired == 3 and desired[3] == false)
callbacks.keys["119"](nil, true)
assert(#desired == 4 and desired[4] == true)
assert(assert(dluma.std.progress_load("magic-story-primary")).data == original)
callbacks.unload()
print("PASS magic equipment preference entrypoint")
